# The interface and TotalMix FX

Tonkori works with any Core Audio interface. With an RME interface it also talks to TotalMix FX, so the hardware mixer does the monitoring and Tonkori can check the path from the converters bit for bit.

## Latency and sync

<figure class="wide" data-shot="win-settings-latency"><figcaption>Settings, Latency & sync.</figcaption></figure>

{{Tonkori DAW > Latency & Sync...}} shows what the driver reports: the device, its safety offset and the buffer, and the plug-in delay.

To measure the real round trip, patch an output to an input with a cable, or use TotalMix's loopback, and click **Measure**. Recordings are shifted by the reported latency plus any extra offset found there.

The same page holds the sync offset for video.

## Set up TotalMix FX, once

<figure class="wide" data-shot="win-totalmix"><figcaption>The TotalMix FX window, on its Interface page.</figcaption></figure>

Tonkori talks to TotalMix FX 2.1 or later over its **Global OSC** interface.

1. In TotalMix FX choose **Options > Settings > OSC** and pick a Remote Controller slot. Set it like this:
   - **In Use** ticked.
   - **Port incoming** 7004 and **Port outgoing** 9004.
   - **Remote Controller Address** 127.0.0.1.
   - **Compatibility (Mode):** Global OSC.
   - Under **Details**, tick **Send changes** and **Send status**.
2. Tick **Options > Enable OSC Control**.
3. In Tonkori open {{Window > RME TotalMix FX...}} and tick **Connect to TotalMix FX**. The window names the interface and its serial number when it answers.

## The record path

The window shows what TotalMix does to the channels you record.

- It flags an output with **Loopback** on. That records the output's mix instead of the input, with the output's EQ and dynamics.
- It flags **EQ**, **Dynamics** or **Low Cut** on an input. Those are recorded only if TotalMix's "EQ+D for Record" option is on.
- **Clean** means the DAW gets the converters' signal untouched.

## Zero-latency monitoring

Armed tracks are heard through TotalMix's hardware mixer and not through the DAW. Their inputs are raised in the submix of Main Out, and of any Phones you tick. This happens when stopped or recording (Auto Input), or whenever armed.

Meanwhile the DAW's own monitoring of those inputs is off, so nothing is heard twice. On disarm, every send goes back to exactly what it was. If TotalMix stops answering, nothing is changed until it answers again.

## Control room

Dim, Mono, Speaker B, Talkback and the Main Out level are in the window. **This session** names a TotalMix snapshot that loads when the session opens.

## Verify the bit-exact path

**Verify Bit-Exact Path** sends a 24-bit pseudo-random signal out of an output you choose. An unused one is picked for you. It goes through TotalMix with Loopback on, at unity, with that output's processing off, and back into the DAW, where every sample is compared.

The result is one of three: bit-exact, a level difference in dB, or the number of samples that changed, which points to processing, dither or a sample-rate mismatch. It also gives the digital round trip in samples beside what the driver reports. Every TotalMix setting the test touches is put back afterwards.

## Headphone mixes

On the **Headphone Mixes** tab, **New Headphone Mix...** asks for the musician's name and their TotalMix output: Phones, or any output pair.

- It makes a bus called "Cue: name" with a pre-fader send from every track, starting at each track's fader level. Balance it in the mixer like any send.
- The bus plays on the DAW output of the same number, so the playback reaches the headphones through TotalMix.
- When a track is armed, its live input is mixed straight into that output's TotalMix submix, at the track's send level plus the bus fader. The musician hears themselves with no latency.
- Disarming puts the TotalMix submix back exactly as it was.

The mixes are part of the session.

## Room correction

On the **Room** tab, the correction runs in the interface's own DSP. It costs no CPU, affects only what you hear on Main Out, and is never recorded or exported.

1. Plug a measurement microphone into an input. Choose it as **Microphone**, and your monitors as **Speakers (DAW out)**.
2. Put the microphone at your listening position, at ear height, pointing at the ceiling.
3. Click **Measure Speakers**. Each speaker plays a sine sweep from 10 Hz in turn, with Room EQ switched off, so the bare room is measured. The graph shows each speaker's response, with its arrival time and level below.
4. Click **Write to Room EQ**. Up to six bell bands a side (TotalMix bands 2 to 7) cut the room's resonances below **Correct up to**, 500 Hz by default.

Dips get at most **Max boost**: a dip is usually a cancellation, and boosting it only wastes headroom. Arrivals and levels are matched too. Room EQ's delay holds back the nearer speaker, and its volume calibration lowers the louder one.

- **House curve** aims for +2 dB at 20 Hz, easing to flat at 150 Hz.
- **Measure Again** measures with the correction on and draws the result over the original.
- **Room EQ On** switches it for comparison.
- **Put Back Previous** restores what TotalMix had before Tonkori's first correction.

## Listening level

Calibrate Main Out once with an SPL meter at the listening position, C-weighted, slow.

1. Click **Pink Noise Left**. Band-limited pink noise (500 Hz to 2 kHz, −20 dBFS RMS) plays from the left speaker.
2. Type what the meter reads.
3. Choose the **Reference** (79, 82, 83 or 85 dB SPL per speaker) and click **Calibrate**.

**This session listens at** stores a level with the session: the reference, or so many dB from it. TotalMix's Main Out goes there whenever the session opens.

## Clock watch

On the **Clock** tab, Tonkori times the interface's sample clock against the Mac's, from the time stamps Core Audio puts on every buffer. It says one of four things.

| It says | Meaning |
|---|---|
| Steady | Two free-running crystals differ by tens of ppm. Up to 200 ppm is normal |
| Off speed | The interface follows an external clock at the wrong speed: pull-up or pull-down, varispeed, a drifting master |
| Wrong rate | The MADI or word clock master runs at another sample rate |
| Lost lock | There were interruptions in the last minute |

Starting a recording while the clock is not steady shows a warning in the transport.

> **Caution** TotalMix FX does not report its clock source over OSC. When the clock watch warns, check TotalMix's own Settings.

## Control surfaces

Tonkori works with surfaces that speak HUI or Mackie Control over MIDI, and with Extenders beside them. Choose {{Transport > Control Surfaces...}}, then **Add Surface**, its protocol and its two MIDI ports, then **Apply**. The list belongs to this Mac: it stays from session to session.

| On the surface | In Tonkori |
|---|---|
| Faders | The tracks' volume, by the mixer's own scale. The motors follow, and leave a fader alone while your hand is on it |
| Touching a fader | A touch of the volume, so automation in Touch, Latch and Write records it |
| Knobs | Pan, a send, or a plug-in's parameters (below). Each turn is one step of Undo, and a touch for automation |
| Mute, Solo, Record Ready | As the track's own buttons, with its groups, its safes and the solo mode |
| Bank and Channel buttons | Eight tracks on, or one |
| Play, Stop, Record, Rewind, Fast Forward, Zero, Loop | The transport |
| Jog wheel | The cursor, by the step set in {{Edit > Nudge}}. With Scrub lit you hear the sound under it. With Shuttle lit, on a HUI, it sets a speed: a quarter of normal speed for each step, either way |
| Timecode display | The app's own counter. SMPTE/Beats changes that counter between timecode and bars and beats |
| Displays and meters | The tracks' names and their levels |

What the knobs do:

| Press | The knobs | Pressing a knob |
|---|---|---|
| Pan | Each strip's pan | Puts it in the centre |
| Send | Each strip's first send, half a decibel a step. On a Mackie Control each further press of Send goes to the next one. On a HUI, Send A to Send E choose | Turns the send off, and on again where it was |
| Plug-in | The selected track's plug-ins, one a knob, then the parameters of the one you open. Left and Right turn the page, Up and Down go to the plug-in before or after, and Plug-in goes back to the list | Opens the plug-in. On a parameter, puts back its default |

A HUI shows its plug-in on the four knobs and the display it has for that, so its strips keep the pan or the sends. Insert/Param goes between the list and the parameters, its scroll knob turns the page, and Bypass is the plug-in's. An Extender carries on with the next eight parameters.

The strips are the mixer's, in its order. Hidden tracks are left out. Each move of a fader is one step of Undo.

A MIDI input that a surface uses no longer reaches the tracks, so its faders are never recorded as notes.

## Power

<figure class="wide" data-shot="win-power"><figcaption>The Power window, with the tracks in order of what they cost.</figcaption></figure>

{{Window > Power...}} lists every track by processor use, with its heaviest plug-in, and names the engine ("64-bit engine"). Each plug-in's share of the audio time also shows as a line under its slot. Freeze and the buffer modes are in the same window.

Audio files are read ahead 15 to 30 seconds from memory on a Mac with 16 to 32 GB, so a slow or external drive stalls nothing.

{{Window > Performance...}} shows where the time goes, live: the last 10 seconds of audio blocks against their deadline, the display's refreshes, and the five tracks whose plug-ins take most of the deadline.

## Other interfaces

**RAVENNA and AES67** reach a Mac through Merging's Virtual Audio Device. Tonkori sees it as a Core Audio device, up to DXD and DSD256 rates.

**Hardware inserts** put an outboard unit in a track's chain through an output and an input of the interface.

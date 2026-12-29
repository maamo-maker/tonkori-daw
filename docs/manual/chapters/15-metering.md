# Metering and loudness

The meters follow the published standards, and their ballistics are checked against the standards' figures in every build's self-test.

## Meter scales

{{View > Meter Scale}} chooses the scale every mixer strip shows.

| Scale | Standard or behaviour |
|---|---|
| Digital peak | Sample peak |
| True peak | Oversampled, as an inter-sample peak meter |
| VU | IEC 60268-17: 99 percent in 300 ms, 1.25 percent overshoot |
| PPM Type I | DIN and Nordic, with their tone-burst and return ballistics |
| PPM Type II | BBC and EBU |
| K-System | K-20, K-14, K-12 |
| RMS | AES17 |

**Reference Level**, in the same menu, sets the alignment level, 0 VU: −18 dBFS (EBU R68) by default, or −20 (SMPTE), −14, −12 or −9. Templates set their own: Film Scoring and Symphonic Orchestra Recording open at −20.

## The Meter Bridge

<figure class="wide" data-shot="win-meter-bridge"><figcaption>The Meter Bridge.</figcaption></figure>

{{Window > Meter Bridge}} [[Opt Cmd J]] shows the master on two VU needles, the bar meter in the chosen scale, correlation, a goniometer, a third-octave spectrum, and the session's maximum peak and true peak. It also shows a meter for every track and bus with its peak. Click a peak to reset it.

The needles move as a real meter's do, drawn on the display's refresh.

## The loudness meter

<figure data-shot="win-loudness"><figcaption>The Loudness window.</figcaption></figure>

{{Window > Loudness Meter}} [[Opt Cmd U]] reads the master's loudness (LUFS, to BS.1770) and true peak.

## Measure without writing a file

{{Window > Measure Loudness (Live Re-render)...}} [[Ctrl Opt Cmd U]] renders the loop, or the session, through the master as an export would, and measures it as it comes out. No file is written.

## Loudness Check

**Loudness Check** is a Tonkori processor you insert on a bus or the master. It measures against a target and says PASS, HIGH, LOW or OVER.

| Targets |
|---|
| EBU R128 and R128 S1 |
| ATSC A/85 |
| ARIB and OP-59 |
| Netflix, Apple, Spotify / YouTube, Amazon |
| Custom |

It shows integrated, short-term and momentary loudness, range and true peak, with PPM (DIN, Nordic, BBC, EBU), VU and true-peak bars, a goniometer, and a loudness history of up to 2 hours. It can measure only while playing, and it saves a report.

Its **Layout** choice weighs immersive layouts up to 22.2 as BS.1770 does. See [Tonkori Immersive](#immersive).

## The other meters

All are Tonkori processors, inserted like any plug-in.

| Meter | What it shows |
|---|---|
| Level Meter | Peak and VU and their difference, or any PPM, K-System, RMS or true-peak scale, with 0 VU reference, return speed, peak hold and ranges |
| Phase Scope | A goniometer, as dots or lines, or a stereo meter, with correlation, for any two channels |
| Surround Meter | Bars and a 360-degree level picture by speaker layer, LFE separately, and the phase of any pair |
| Modulometer | A quasi-peak meter with a mechanical needle |
| DC Meter | DC offset per channel, with an optional 2 Hz DC filter |
| Wordlength Meter | The bits actually in use, bit by bit, per channel |

## The reference strip

<figure data-shot="win-reference-strip"><figcaption>The Reference Strip.</figcaption></figure>

{{Window > Reference Strip}} compares your mix with a reference track at matched loudness. {{Window > Reference A/B}} switches between them. The reference can be a song or a whole film: its length does not matter.

## The skin light

The 3-point line along the top of the Edit window is the master level as light. Where the master went over, a vermilion mark stays at that place in the session. Click the line to clear the marks.

## Try it

1. Open the Meter Bridge with [[Opt Cmd J]] and play.
2. Choose {{View > Meter Scale}} and switch from digital peak to VU. Watch the same passage.
3. Select a chorus, loop it with [[Cmd L]], and choose {{Window > Measure Loudness (Live Re-render)...}}.

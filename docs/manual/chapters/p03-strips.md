# Channel strips and preamps

A whole channel in one window: the modern strip, a console channel of the late 1970s, and the microphone preamps that come before everything.

| You want to | Use |
|---|---|
| Equalizer and dynamics in one place, exact | [Channel Strip](#fx-strips--channel-strip) |
| A console's channel, with its limits and its ease | [Desk](#fx-strips--desk) |
| The sound of the preamp itself | [Propylaea](#fx-strips--propylaea) |

The console's two modules also come alone: [Desk EQ](#fx-eq--desk-eq) and [Desk Dynamics](#fx-dynamics--desk-dynamics). The Classic Console uses them.

## Channel Strip

<div data-fx="strip.channel"></div>

A five-band equalizer, a compressor and an expander, with a complete key path. The precise one.

**How it works.** The equalizer has a high-pass, a low shelf, a bell, a high shelf and a low-pass. The compressor and the expander share one curve and one attack, release and hold. The equalizer can come before or after them. The key path chooses what the dynamics listen to: this track or another, before or after the equalizer, the loudest channel, a mono mix, or one channel, through a filter of its own.

Both dynamics can also run **upward**. De-compress lifts what is above the threshold instead of lowering it, to give back life to something squashed. De-expand lifts what is under the threshold, to bring up detail without touching the peaks.

### Controls

```fx strip.channel
b1.on | High-pass on | Off when the plug-in opens
b1.freq | High-pass frequency | Everything below it falls away
b1.q | High-pass Q | Above 0.7 the corner rings a little
b1.slope | High-pass slope | From 6 to 48 dB per octave
b2.on | Low on | Switches the low band in
b2.type | Low shape | Shelf or bell
b2.freq | Low frequency | Where the shelf turns, or the centre of the bell
b2.gain | Low gain | Weight: cut for clarity, boost for body
b2.q | Low Q | The steepness of the shelf or the width of the bell
b3.on | Mid on | Switches the middle band in
b3.freq | Mid frequency | The centre of the bell
b3.gain | Mid gain | How much it adds or takes away
b3.q | Mid Q | Up to 100, so one band can also remove a ring
b4.on | High on | Switches the high band in
b4.type | High shape | Shelf or bell
b4.freq | High frequency | Where the shelf turns, or the centre of the bell
b4.gain | High gain | Air and edge
b4.q | High Q | The steepness of the shelf or the width of the bell
b5.on | Low-pass on | Off when the plug-in opens
b5.freq | Low-pass frequency | Everything above it falls away
b5.q | Low-pass Q | Above 0.7 the corner rings a little
b5.slope | Low-pass slope | From 6 to 48 dB per octave
b*.gain | Gain | Pass filters do not use it
eq.pre | EQ before dynamics | On, the compressor hears the equalized sound. Off, you shape what the compressor made
c.on | Compressor on | Switches the compressor in
c.thr | Compressor threshold | Where compression begins, or where De-compress starts to lift
c.ratio | Compressor ratio | How much the level is held, or lifted
c.att | Attack | For the compressor and the expander
c.rel | Release | For both
c.hold | Hold | Waits before releasing
c.knee | Knee | How gradually each begins
c.up | De-compress (upward) | The compressor raises instead of lowering
e.on | Expander on | Switches the expander in
e.thr | Expander threshold | Below this level the expander acts
e.ratio | Expander ratio | How much quieter, or louder with De-expand, the quiet parts become
e.up | De-expand (upward) | The expander raises quiet sounds instead of lowering them
sc.src | Key source | This track, or the key input
sc.eq | Key EQ on | Filters what the dynamics hear
sc.type | Key EQ type | High-pass, Low shelf, Bell, High shelf or Low-pass
sc.freq | Key EQ frequency | Where the key filter works
sc.gain | Key EQ gain | For the bell and the shelves: makes the dynamics more or less sensitive to that region
sc.q | Key EQ Q | How narrow the key filter is
sc.chan | Key channel | Loudest, Mono mix, or one of the first four channels
sc.pre | Key tap | The key is taken before or after the equalizer
sc.listen | Listen to key | Plays what the dynamics hear
auto | Auto gain | Keeps the output as loud as the input
```

### How to use it

- **A vocal:** high-pass 80 Hz, low shelf −2 dB at 200 Hz, high shelf +2 dB at 10 kHz, compressor 3 : 1 at −20, attack 8 ms, release 120 ms, Key EQ high-pass 150 Hz.
- **Bring up a room microphone:** De-expand on, threshold −40, ratio 1.5.
- **Revive a crushed loop:** De-compress on, ratio 1.5, attack 1 ms.

<div data-fxpresets="strip.channel"></div>

## Desk

<div data-fx="strip.desk"></div>

A console channel, after desks of the late 1970s. Filters, a four-band equalizer, a compressor, and a gate or expander, in either order.

**How it works.** The ranges, the slopes and the timing come from the published figures of large consoles of that time. The attack is a rate, 20 dB in 30 ms or in 3, so small moves are quick and large ones are relaxed. The compressor sets its own make-up gain. You turn few knobs, and none of them goes far enough to do harm. That is why mixing on one is fast.

### Controls

```fx strip.desk
hp | High-pass | Fully left it is off
lp | Low-pass | Fully right it is off
lfFreq | Low frequency | Where the low band turns
lfGain | Low gain | Up to 15 dB either way
lfBell | Low bell | A bell instead of a shelf
lmFreq | Low-mid frequency | The centre of the low-mid bell
lmGain | Low-mid gain | Up to 15 dB either way. The place to take mud out
lmQ | Low-mid Q | 0.5 broad, 3 narrow
hmFreq | High-mid frequency | The centre of the high-mid bell
hmGain | High-mid gain | Up to 15 dB either way. Presence, and harshness
hmQ | High-mid Q | 0.5 broad, 3 narrow
hfFreq | High frequency | Where the high band turns
hfGain | High gain | Up to 15 dB either way
hfBell | High bell | A bell instead of a shelf
cRatio | Compressor ratio | At 1 : 1 the compressor is out; fully right it limits
cThr | Compressor threshold | Where compression begins
cRel | Compressor release | How long the gain takes to come back
cFast | Compressor fast attack | 20 dB in 3 ms instead of 30
cHard | Compressor hard knee | Off, the knee is 10 dB wide
gThr | Gate threshold | Below this level the gate or expander closes
gRange | Gate range | At 0 the gate is out
gRel | Gate release | How long it takes to close
gFast | Gate fast attack | Opens in a tenth of a millisecond per 40 dB instead of 1.5 ms. For drums
gGate | Gate (not expander) | A gate shuts; an expander leans
dynFirst | Dynamics before the equalizer | Off, the equalizer drives the compressor, as most desks do
```

### How to use it

Put it on every channel, as a console would. Set the filters on all of them first, then a gentle ratio, then the equalizer. The mix comes together from many small moves of the same kind. For the feel of the hardware, open the [Classic Console](#menu-window), which does this for you.

<div data-fxpresets="strip.desk"></div>

## Propylaea

<div data-fx="fx.preamps"></div>

Microphone preamps rebuilt from their published figures, and one original. The name is that of the gateway of the Acropolis in Athens: every sound passes through a preamp first.

**How it works.** Each unit is a chain of real stages: input transformer or none, gain stages, output transformer, power rails. The transformers saturate more at low frequencies and are driven by the source's impedance. The class A stages make even harmonics. The gain moves in the steps of the original, and noise rises with it. The plug-in converts your track to the volts a microphone would give (**Recorded at** tells it how much gain was used), so when you turn Gain past that, you drive the unit as you would the real one.

| Preamp | Character | What it is |
|---|---|---|
| Boulder | Transparent | No transformer, fully differential. 18 to 64 dB in 2 dB steps. Leaves almost nothing |
| Saul | American | Transformers in and out, and a discrete op-amp. 34 to 69 dB. Forward, with a hard edge when pushed. Its 3 : 1 output tap lets you push it 9.5 dB further at the same level |
| Rupert | British | Class A, transformers in and out, with its equalizer. 20 to 80 dB in 5 dB steps. Thickens at the bottom, then rounds off |
| Front Range | Original | Tonkori's own: no transformer, two stages, and a load you can choose. 14 to 70 dB |

### Controls

```fx fx.preamps
model | Preamp | Which unit
cal | Calibration | The analogue level that full scale stands for. Lower means the unit works harder at the same digital level
recAt | Recorded at | The gain your recording was made with. Set Gain to the same number and the level does not change
source | Source | What is plugged in: a plain resistance, or a dynamic or ribbon microphone, whose impedance changes the response
gain | Gain | In the unit's own steps, within its own range
pad | Pad | Lowers the input. Not on Rupert
phantom | 48 V | Only where it changes the sound: it puts Front Range's blocking capacitors in circuit
ribbon | Ribbon mode | Bypasses the input capacitors and raises the input impedance (Boulder and Front Range)
lowZ | 300 ohm input | Rewires the input transformer for a low-impedance microphone (Rupert)
line | Line input | Enters after the microphone stage, for colour on a finished sound (Rupert)
tap | 3:1 output tap | (Saul) Lowers the output so the stages can be driven harder
load | Load | What the microphone sees. Low loads dull a ribbon and add weight; high loads open it (Front Range)
eqIn | EQ in | Switches Rupert's equalizer in
hf | High shelf | At 12 kHz (Rupert)
mid | Mid | (Rupert) Narrower as it goes further
midFreq | Mid frequency | The middle band's six positions (Rupert)
lf | Low shelf | (Rupert)
lfFreq | Low frequency | The low shelf's four positions (Rupert)
hpf | High-pass | 18 dB per octave (Rupert)
noise | Unit noise | Adds the unit's own noise, at its published figure. Off by default
polarity | Polarity | Turns the sound over
os | Oversampling | Linear phase is the most exact and adds delay, which the app makes up for. Minimum phase has none to speak of. Zero latency is for playing through it live
```

Controls the chosen unit does not have are dimmed.

### How to use it

1. Choose a unit. Set Recorded at to 40 and Gain to 40: this is the unit, at rest.
2. Turn Gain up one or two steps, and turn the Out gain down by as much. That is drive.
3. On a bass or a kick, listen to Rupert's bottom. On guitars and drums, try Saul with the 3 : 1 tap.
4. To record a dull ribbon that is already recorded, choose Front Range, Source ribbon, and turn the load up.

<div data-fxpresets="fx.preamps"></div>

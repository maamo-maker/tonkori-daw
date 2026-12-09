# The vintage set: what was read, what was taken, what was decided

Build 40 adds five processors after studio equipment of the 1950s to 1970s: Bridge Compressor,
Valve Limiter, Opto Leveler, Passive EQ and Desk. They are Tonkori's own designs. Each is a
behavioral model: published figures (ratios, attack and recovery times, equalizer ranges, how
recovery depends on the program) set the numbers, and the arithmetic was written from those
figures. No circuit, code, panel or product name is copied, and none of the names below
appears in the app.

Every figure taken from a source is checked by the self-test (group 45). Where sources
disagree, or nothing was published, the choice made is listed under "Own decisions".

The time a maker quotes for a recovery ("0.3 s") is used as the time constant: 63 % of the
reduction is released in that time. The sources do not say which convention the makers used.

## Bridge Compressor (diode bridge, after the Neve 2254, 1969)

| Behavior | Published | In Tonkori |
|---|---|---|
| Ratios | 1.5, 2, 3, 4, 6 to 1 | The same five, measured 1.50 to 6.00 |
| Compressor attack | Fixed, 5 ms | 5 ms (measured 4.8) |
| Compressor recovery | 400 ms, 800 ms, 1.5 s, Auto | The same |
| Limiter | Over 100:1; attack 1 ms or 100 µs; recovery 100, 200, 800 ms, Auto | The same |
| Order | The compressor feeds the limiter | The limiter reads what the compressor leaves |
| Auto recovery | Composite: quick for a lone peak, slow for sustained level | Two parts: 150 ms and 3 s |
| Onset | Smooth; the ratio is reached within 5 to 10 dB of the threshold | An 8 dB knee that opens at the threshold |
| Distortion | 0.03 % at 0 dBu, 0.2 % at +15 dBu | Second harmonic: 0.031 % at -18 dBFS, 0.18 % at -3 dBFS |

Sources:
- https://vintageking.com/blogs/around-the-shop/around-the-shop-neve-2254a-compressor (history, 5 ms attack, limiter attack, Auto)
- https://vintageking.com/products/neve-2254-e-vk-racked-pair-6706k-6712k-vintage (ratios, attack and recovery values)
- https://www.soundonsound.com/reviews/neve-2254r (ratios, thresholds, Auto adjusts attack as well as recovery)
- https://www.ams-neve.com/?p=3474 (Auto is composite and self-adjusting)
- https://help.uaudio.com/hc/en-us/articles/33536131639956-Neve-Dynamics-Collection-Manual (compressor feeds the limiter)
- https://abbeyroadinstitute.nl/blog/neve-2254/ (history)

Own decisions: the Fast position of the compressor's attack (1.5 ms); the two rates of the
automatic recovery and how quickly its slow part fills (400 ms); the amount of third harmonic
the bridge adds as it reduces (none at rest, rising with reduction); 0 dBu taken as -18 dBFS;
a rectifier that holds each peak for 5 ms so a steady tone meets a steady curve.

Not modeled: the originals also vary the attack in the Auto position; transformer saturation
at low frequencies. The distortion figures come from the first reading for this work; the page
they came from was not kept, so treat the pair of numbers as the target the model was built
to, not as a quotation.

## Valve Limiter (variable-mu, after the Fairchild 660 and 670, 1959)

| Position | Published attack | Published release | In Tonkori |
|---|---|---|---|
| 1 | 0.2 ms | 0.3 s | 0.2 ms, 0.3 s |
| 2 | 0.2 ms | 0.8 s | 0.2 ms, 0.8 s |
| 3 | 0.4 ms | 2 s | 0.4 ms, 2 s |
| 4 | 0.8 ms (one retailer lists 0.4) | 5 s | 0.8 ms, 5 s |
| 5 | 0.4 ms | Automatic: about 2 s after a peak, 10 s after several | 2 s; 10 s once reduction has lasted |
| 6 | 0.2 ms | Automatic: 0.3 s after a peak, 10 s after several, 25 s after sustained level | 0.3 s; 10 s; 25 s |

Also taken: there is no ratio control, and the threshold works as knee and ratio together
(the curve steepens with level, from gentle compression toward limiting); the two channels
can work as left and right or as middle and side (the original cut lacquer that way).

Sources:
- https://www.soundonsound.com/reviews/fairchild-660-670 (six positions, attacks from 0.2 to 0.8 ms, threshold behavior)
- https://vintageking.com/products/fairchild-670-stereo-compressor-limiter-310-vintage (attack by position, release from 10 dB of limiting)
- https://www.thomann.co.uk/fairchild_670.htm (the six pairs; lists 0.4 ms for position 4 and 0.2 s for a single peak in position 5)
- https://mixdownmag.com.au/features/gear-icons-fairchild-670/ (0.2 to 0.8 ms, 0.3 to 25 s, positions 5 and 6 automatic)
- https://uaudio.com/webzine/2003/december/text/content4.html (positions 1 to 4 fixed, 5 and 6 follow the program; lateral and vertical)
- https://www.telefunken-elektroakustik.com/product/fairchild-670 (distortion under 1 %; positions 5 and 6 automatic)

Own decisions: position 5's single-peak release is 2 s (one retailer lists 0.2 s); how fast
the later stages fill (1.5 s and 1 s for the second, 8 s for the third); the shape of the
curve (the slope begins at 1:1 and steepens over a width set by the Curve control toward
20:1); the amounts of harmonic color.

## Opto Leveler (light cell, after the Teletronix LA-2A, early 1960s)

| Behavior | Published | In Tonkori |
|---|---|---|
| Attack | About 10 ms on average | 10 ms for the quick part of the cell |
| Release, first half | About 60 ms for 50 % | Half released in 71 ms (measured) |
| Release, the rest | 0.5 to 5 s, depending on the program before (the original manual, as quoted by its maker today, says 1 to 15 s) | 0.5 s after a short phrase, 3 s after 30 s of level (measured), 5 s at most |
| Ratio | About 3:1 (some say 4:1) to compress; steeper to limit | 2.9:1 and 10:1 (measured) |
| Controls | Two: peak reduction and gain | The same two, plus mode |

Sources:
- https://en.wikipedia.org/wiki/LA-2A_Leveling_Amplifier (10 ms; 60 ms for half; 0.5 to 5 s)
- https://www.uaudio.com/webzine/2003/june/text/content4.html (the original manual's wording: 60 ms for half, then 1 to 15 s; a composite, program-dependent release)
- https://help.uaudio.com/hc/en-us/articles/206356233-Teletronix-LA-2A-Classic-Leveling-Amplifier (specification: 10 ms; 0.06 s; 0.5 to 5 s)
- https://www.sweetwater.com/insync/why-doesnt-an-la-2a-have-all-the-compression-controls/ (about 3:1)

Own decisions: the cell is two parts, 60 % quick (released with a 40 ms time constant) and
40 % slow; the slow part's time grows with a memory that fills in 3 s and empties in 15 s;
the limiter's ratio; the HF emphasis in the detector; the tube stage's second harmonic.

## Passive EQ (after the Pultec EQP-1A, 1950s)

| Band | Published | In Tonkori |
|---|---|---|
| Low boost | Shelf, 0 to 13.5 dB at 20, 30, 60, 100 Hz | The same |
| Low cut | Shelf, 0 to 17.5 dB at the same frequencies | The same |
| High boost | Peak, 0 to 18 dB at 3, 4, 5, 8, 10, 12, 16 kHz, bandwidth sharp to broad | The same |
| High cut | Shelf, 0 to 16 dB at 5, 10, 20 kHz | The same |
| Boost and cut together | They do not cancel: useful curves come from using both | Lift at the bottom with a dip above it |

Sources:
- https://www.scribd.com/doc/249850972/Pultec-EQP-1A-Manual (the specification)
- https://musictech.com/2014/05/pultec-eqp-1a/ (ranges; boosting and cutting together)
- https://www.sweetwater.com/insync/pultec-shootout-with-sound-samples/ (the low boost reaches far up the band; passive network with make-up gain)
- https://vintageking.com/products/pultec-eqp-1a-tube-program-equalizer-4551-vintage (band list; bandwidth 0 = sharp, 10 = wide)

Own decisions: both low shelves are first order (6 dB per octave); the boost turns at 1.5
times the marked frequency and the cut at 3 times, so the cut still holds where the boost
has let go; the bandwidth runs from Q 2.8 to Q 0.55; the make-up stage's second harmonic.
The original's curves were not traced, so the dip's exact place is this design's, not theirs.

## Desk (console channel, after the SSL 4000 E, late 1970s)

| Behavior | Published | In Tonkori |
|---|---|---|
| Compressor ratio | 1:1 to limiting, continuous | 1 to 20, the top of the knob limiting |
| Compressor attack | 30 ms for 20 dB, or 3 ms (Fast) | Rates: 27.8 ms and 2.8 ms measured for 20 dB |
| Compressor release | 0.1 to 4 s | The same |
| Knee | Soft, from the fourth revision | Soft (10 dB), with a Hard switch |
| Make-up | Automatic | From ratio and threshold |
| Gate / expander | Range 0 to 40 dB; attack 1.5 ms for 40 dB or 100 µs; release 0.1 to 4 s; gate or 2:1 expander | The same |

Sources:
- https://solidstatelogic.com/channel-strip-guide (soft knee, fast and slow attack, logarithmic release)
- https://shop.solotech.com/en-ca/products/ssl-x-rack-4000-e-series-dynamic (attack and release figures)
- https://www.gak.co.uk/en/solid-state-logic-611dyn-e-series/918900 (range, thresholds, attack, release)
- https://support.download.solidstatelogic.com/Legacy/User%20Manuals/82S6XR0L0A%20-%20X-Rack%20E%20Series%20Dynamics.pdf (the attack is a controlled linear rate)
- https://www.waves.com/1lib/pdf/plugins/ssl-g-channel.pdf (expander by default, switchable to gate)

Own decisions: the equalizer's ranges (low 30 to 450 Hz, low mid 200 Hz to 2.5 kHz, high mid
600 Hz to 7 kHz, high 1.5 to 16 kHz, each 15 dB either way) and filter slopes (18 dB per
octave high-pass, 12 low-pass); thresholds in dBFS; the gate's 3 dB of hysteresis and 10 ms
hold; a detector that holds the level for 10 ms so the attack rates are met; no added color.
The original's equalizer curves were not traced.

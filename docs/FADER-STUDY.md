# The Tonkori fader: a study (Classic Console brief, 5.3)

What a fader has to do: be ridden for hours, read at a glance among many others, and say what it controls.
This note is what the design rests on, then the design.

## What consoles do

**Travel.** Console faders travel 100 mm (Penny & Giles, Alps K-series, Midas, Yamaha CS1D, DiGiCo SD12);
some 104 mm. A longer travel is finer control for the same hand movement, which is why the long fader is the
console's signature.

**Law.** The scale is logarithmic in position and dense where a mix is ridden: unity sits about three
quarters of the way up, so a small movement near 0 dB is a fraction of a dB while the same movement low down
is several dB. The top of the travel is +10 dB on most desks (CS1D, SD12, QL, DM3), +6 or +12 on others. Digital
desks calibrate their motor faders at -inf, -20, 0 and +10 dB, which is the shape of the scale in four points.

**Cap.** A recessed top that the finger sits in, and one high-contrast index line across the cap, read against
the scale printed beside the slot. Yamaha's CL caps were redesigned for two aims: that the engineer's intent is
expressed accurately, and that the faders can be worked for long periods without fatigue.

**What it controls.** Colour says it: a VCA master's cap is red on several desks and DAWs (Studio One), and
Soundcraft lights each fader by its job (none for a channel, orange for an aux send, green for a group, blue for
a VCA). The channel's name is on a scribble strip at the fader, where the eye is while riding it; DAWs with VCAs
show the VCA's name in a small strip under each member fader.

**Meters.** Beside the fader, the full length of it; small LED meters become unreadable unless seen from above
(a reviewer's one complaint about a controller's otherwise solid faders).

**Fader against knob.** In a listening study of level-setting interfaces, the fader layout matched channels
better and with fewer errors than rotary dials.

## The Tonkori fader

| Decision | From | Where |
|---|---|---|
| 0 dB at 75 % of the travel; +6 dB at the top (the engine's ceiling); then 10 dB steps that shorten as the level falls: -10 at 55 %, -20 at 40 %, -30 at 29 %, -40 at 20 %, -60 at 9 %, -inf at the bottom. Straight between those points, as a printed scale is | Law, travel | `src/ui/FaderLaw.h`; the same law on every strip, the Classic Console's and the track headers' volume |
| Around unity one percent of the travel is 0.37 dB; at -50 dB it is 1.82 dB | Law | Self-test 57 measures it |
| Steps of a tenth of a dB; whole dB below -60; the bottom snaps to -inf | Law | Self-test 57 |
| The scale printed on the plate beside the slot in the law's own figures: 6, 0, 10, 20, 30, 40, 60, and the infinity sign at the bottom; ticks between at 3, 5, 15, 25 and 50; 0 longer and in full ink | Scale | Every strip; a short strip keeps 0, 10 and 30 |
| Unity lit across the slot, as a detent you can see | Law, cap | The slot |
| A cap a little taller than wide (the finger lies along the travel), its top dished, one index line in the cap's contrasting ink | Cap | `relief::faderCap` |
| The index line carried out of the cap as a hairline to the scale, brighter while the cap is held: the level is read where line meets figure, not estimated across a gap | Cap, legibility | `faderlaw::draw` |
| The cap's colour says what the fader is: a channel's is the plain pale metal (on Paper, ink), a bus's (a subgroup) is ochre, the master's vermilion | What it controls | Every strip, both views |
| On a long strip the name sits on its scribble strip just above M, S and R, at the fader; a narrow band of the track's colour stays at the top of the strip | Scribble strip | Classic Console |
| The meter the full length of the fader, beside it | Meters | Every strip |

VCAs are not in Tonkori yet; when they come their caps take the master's red family, as desks do, and each
member fader shows the VCA's name under it.

## Sources

- [Sound On Sound: Are all faders created equal?](https://www.soundonsound.com/sound-advice/q-are-all-faders-created-equal)
- [Midas PRO FADER data sheet (100 mm travel)](https://www.fullcompass.com/common/files/38657-PROFADER200MMDataSheet.pdf)
- [Yamaha CS1D reference manual: 100 mm faders, -inf to +10 dB](https://www.manualslib.com/manual/393152/Yamaha-Cs1d.html?page=249)
- [DiGiCo SD12: 100 mm motorised faders, -inf to +10 dB](https://shop.solotech.com/products/digico-uk-limited-sd12-digital-mixing-console)
- [Yamaha QL: fader calibration at -inf, -20, 0 and +10 dB](https://www.manualslib.com/manual/1069349/Yamaha-Ql5.html?page=238)
- [Yamaha: developer interview on the CL series fader knobs](https://usa.yamaha.com/business/audio/why-yamaha/interview/knobs.html)
- [Sound On Sound: Studio One VCA channel (red cap, scribble strip under each fader)](https://www.soundonsound.com/node/4933578)
- [Sound On Sound: Studio One, using the VCA channel](https://www.soundonsound.com/techniques/studio-one-using-vca-channel)
- [Soundcraft Vi1 manual: FaderGlow colours](https://www.manualslib.com/manual/847289/Soundcraft-Vi1.html?page=171)
- [Sound On Sound: Softube Console 1 Fader review (meter LEDs)](https://www.soundonsound.com/reviews/softube-console-1-fader)
- [Mycroft, Reiss, Stockman: interface study of audio mixing (faders against dials)](https://dhi.ac.uk/books/icmem2015/audio-mixing)

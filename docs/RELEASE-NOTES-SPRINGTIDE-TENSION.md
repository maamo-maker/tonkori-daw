# Springtide: no click when Tension is turned (Branch 1, 23 Dec)

The owner approved this pull request on 22 Dec, when self-test group 199 failed now and then on Springtide's Tension.
Pull request #86, since merged, made that group the same in every run and allowed for the springs' resonances. This one
fixes the fault that was there beside them.

| Item | State | How it is checked |
|---|---|---|
| Turning Tension changed the springs' round trip, their dispersion and their gain in one sample, in the middle of the wave: a click. With a 100 Hz tone alone going in, what came out above 2 kHz was as loud as the tone (+0.8 to +5.6 dB of it, over 30 serial numbers). Exact did the same, more quietly (-16 dB) | **Fixed**. The springs glide to the new tension, or to the new lengths, in about an eighth of a second, and what is ringing in them bends in pitch on the way, as a spring does when you tighten it. Above 2 kHz there is now -33 dB of the tone at the most | Group 169, written first: five moves of Tension and Exact, two serial numbers, at 44.1, 48 and 96 kHz |
| At a steady Tension the sound is what it was. The springs' 40 allpasses are now in their power-normalized form, which keeps the wave's energy while they change, and takes half the memory | **Built** | Group 169: the new form against the old, -277 dBFS (under -140), at 44.1, 48 and 96 kHz and three tensions |
| The level while Tension moves: the resonances are still there, as they should be | **Kept** | Group 169: never 3 dB louder than the loudest place on the way, held; noise stays level. Group 199 as #86 left it |

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.

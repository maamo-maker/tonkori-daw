# Tonkori Miniatures, stage 2: the instruments

The build prompt is `docs/prompts/BUILD64-MINIATURES.md` (stage 2); the audit is `docs/AUDIT-MINIATURES-STAGE2.md`.
This file records, per instrument, what it borrows, the figures its group measures, and the sources of anything
named after the world (tunings, formant tables).

## The instrument path (group 157)

`src/fx/Instrument.h`. Notes at their exact samples; A4 = 440 Hz, equal temperament, in double; the sustain pedal,
pitch bend (2 semitones each way), the mod wheel, channel pressure, all notes off and all sound off; a voice
allocator whose stolen voice fades over 2 ms in a slot of its own while the new note starts on time. Instruments are
listed under Plug-ins > Tonkori Built-in > Instruments, in the plug-in library's Instruments, and in Track > New
Instrument Track. An instrument picked for a track takes the place of the one there (one undo step); a note tool goes
just before it; effects and the console's EQ and dynamics go after it.

MIDI notes hold a Miniature effect's hands: middle C (note 60) the first hand, the C sharp above it the second, and so
on up (Noctiluca's sixteen pads take the sixteen notes from middle C).

## Quintile (group 158)

`src/fx/QuintileDsp.h`, `src/fx/FxQuintile.cpp`. Plucked strings over one hollow body, with five open strings that
ring in sympathy. Face: Body, Pluck, Decay, Sympathy. Under the lid: the open strings' tuning, Key, Exact. Hand:
Strum. The serial sets the strings' stiffness (within 20 %), each open string's tuning (within 2 cents) and the
body's air mode (within 3 %).

Measured: in tune within 1 cent from C2 to C6; plucked at the middle, every even harmonic dropped 20 dB from the level its odd
neighbours set; an open string rings for a note sharing a partial with it and stays 20 dB quieter for one sharing none;
Decay (C3's fundamental to -60 dB) within 10 %; every preset's "Rings ... s" within 10 %.

### The open strings' tunings

The five open strings take the tunings of the five-string banjo, the instrument whose fifth, short string is a drone
that rings beside the melody. Quintile does not claim to be a banjo: its body and strings are its own. Low string to
high, the short string last (MIDI note numbers in Quintile: D3 = 50, G4 = 67):

| Tuning | Notes | Sources |
| --- | --- | --- |
| Open G | g D G B D (G4, D3, G3, B3, D4) | Deering Banjos, "How to tune a banjo" (the standard five-string tuning); LilyPond's predefined `banjo-open-g-tuning` (gDGBD); ArtistWorks' banjo tuner (G4 392.00 Hz, D3 146.83 Hz, G3 196.00 Hz, B3 246.94 Hz, D4 293.66 Hz) |
| C | g C G B D | LilyPond's `banjo-c-tuning` (gCGBD); Deering Banjos ("C" or "drop C" tuning) |
| Sawmill | g D G C D | Gold Tone ("Sawmill Tuning", the second string raised to C); LilyPond's `banjo-modal-tuning` (gDGCD); Deering Banjos ("Sawmill" or "Mountain Minor", G sus 4) |
| Open D | a D F# A D | LilyPond's `banjo-open-d-tuning` (aDF#AD); Gold Tone ("D Tuning", the fifth string at F# or A) |

Sources (read 17 Dec 2026):

- Deering Banjos, How to tune a banjo: https://help.deeringbanjos.com/knowledge/how-to-tune-a-banjo
- LilyPond 2.27 Notation Reference, Banjo: https://lilypond.org/doc/v2.27/Documentation/notation/banjo
- Gold Tone, banjo tunings: https://goldtonemusicgroup.com/articles/?p=89
- ArtistWorks, free online banjo tuner: https://go.artistworks.com/free-online-banjo-tuner
- Wikipedia, Sympathetic string (resonance at the unison, fifth, fourth and major third):
  https://en.wikipedia.org/wiki/Sympathetic_string

### The physics

- Digital waveguide strings: K. Karplus and A. Strong, "Digital Synthesis of Plucked-String and Drum Timbres",
  Computer Music Journal 7 (2), 1983; D. Jaffe and J. O. Smith, "Extensions of the Karplus-Strong Plucked-String
  Algorithm", Computer Music Journal 7 (2), 1983 (the allpass tuning, the decay control, the pluck position).
- A pluck at 1/n of the string leaves out every n-th harmonic: the Fourier series of the plucked string's first shape.
  Quintile lays the shape over the loop's whole period and primes the loop filters with it, so a pluck at the middle
  leaves the even harmonics out from the first sample (laid over the delay line alone, the 2 or 3 samples the filters
  hold broke the shape's symmetry and let them back in, 9 dB down instead of 20).

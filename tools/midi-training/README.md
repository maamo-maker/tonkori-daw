# How Convert to MIDI's detectors are trained

Two small networks, made for Tonkori: one hears drums, one hears notes. `.github/workflows/midi-training.yml` runs all
of this on GitHub's own machines; nothing here is part of the app but the finished weights.

| Used to learn from | Licence |
| --- | --- |
| E-GMD and Groove (Google Magenta): drummers on an electronic kit | CC BY 4.0 |
| GuitarSet (Xi et al., 2018), players 0 to 4 | CC BY 4.0 |
| MusicNet (Thickstun et al., 2017), its training part | CC BY 4.0 |
| Slakh2100 (Manilow et al., 2019), its training part | CC BY 4.0 |
| VocalSet (Wilkins et al., 2018) | CC BY 4.0 |
| POP909 (Wang et al., 2020): the notes only, played by the instruments below | MIT |
| FluidR3, TimGM6mb, Csound's GM bank, AVL drumkits, Hydrogen's drumkits | as packaged by Debian (free) |
| Swirly Drums, Big Rusty Drums, Unruly Drums, Emilyguitar (Karoryfer), Virtuosity Drums (Versilian), jRhodes3c | CC0, or free for musical use |

What is only tested on is never trained on: GuitarSet's player 5, MusicNet's and Slakh's test parts, MAESTRO, URMP,
MDB Drums, GTSinger, Filosax, and the instruments of two whole sample libraries.

`touch.py` fits the four weights that say how hard a key was struck (AudioToMidi.h, `touch`), on the same instruments and songs.

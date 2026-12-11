# The shipped HRTF set

`TH-Koeln-KU100-L2354.sofa` is the binaural monitor's default HRTF set (Tonkori Immersive, phase 5). Tonkori ships it
unmodified, and reads it through libmysofa when the session starts. It is resampled at load time when the session
runs at a rate other than 48 kHz.

- **What it is:** far-field head-related impulse responses of a Neumann KU100 dummy head. There are 2354 directions
  on a Lebedev grid, each 128 taps long at 48 kHz.
- **Who made it:** Benjamin Bernschütz, Fachhochschule Köln (now TH Köln), Germany. Reference: B. Bernschütz, "A
  Spherical Far Field HRIR/HRTF Compilation of the Neumann KU 100", Fortschritte der Akustik, AIA-DAGA 2013,
  Merano.
- **Licence:** Creative Commons Attribution-ShareAlike 3.0 (CC BY-SA 3.0). The full text is in
  `LICENSE-TH-Koeln-KU100-L2354.txt`. The file's own `License` attribute says the same ("CC 3.0 BY-SA"), and
  the self-test reads it from the file.
- **Where this copy comes from:** the libmysofa repository (BSD-3-Clause), file `tests/FHK_HRIR_L2354.sofa`, at
  the commit pinned in `deps.lock`.
  - sha256: `2ea43983a5090d0105db5c55b8455f7b8e199b09fbd0d34e6f2c6566bcb8a2c1`

## Why not SADIE II

The design note named SADIE II (University of York) as the candidate. The SADIE II files at hand carry two
licences that disagree, so neither was shipped:

- `D1_48K_24bit_0.3s_FIR_SOFA.sofa` comes with an Apache-2.0 licence file, but its own `License` attribute is the
  University of York's Non-Commercial Licence.
- `H20_44K_16bit_256tap_FIR_SOFA.sofa` has the same mismatch.

The TH Köln set's licence is the same in the file and beside it. It allows redistribution with attribution, which
the Binaural window gives.

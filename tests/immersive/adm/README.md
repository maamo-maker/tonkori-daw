# EAR vectors for ADM in BW64 (self-test group 76)

Written by `tools/ear-oracle/adm_vectors.py`; the self-tests read them and never run Python.

- `ear-rect_*.wav`, `ear-test_bwf.wav`: test files from the EBU ADM Renderer (EAR) at commit
  `5bb17b4278e8e67f24f90efb7a81a8aea7aed4f3`, copied unchanged under EAR's licence (BSD-3-Clause-Clear,
  `EAR-LICENSE.txt` in this folder).
- `ear-written.wav`: an ADM BW64 file made by EAR's own ADM builder and BW64 writer.
- `ear-*.json`: what EAR reads in each file. `ear-reads-tonkori.json` is EAR's reading of the file the
  self-test writes (`phase7 scene.wav` in the self-test's `adm` folder).

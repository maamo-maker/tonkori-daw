# EAR as a test oracle

The EBU ADM Renderer (EAR, BSD-3-Clause-Clear) is the reference implementation of ITU-R BS.2127.
Tonkori Immersive's renderer is tested against gains EAR computes for the same inputs. The
reference vectors are generated once, with this folder's two stand-ins, and stored in
`tests/immersive/`; the self-tests never run Python.

- Clone EAR at the pinned commit `5bb17b4278e8e67f24f90efb7a81a8aea7aed4f3`
  (https://github.com/ebu/ebu_adm_renderer) next to the repository, outside it.
- Python needs numpy, scipy, lxml, attrs, six and PyYAML. `importlib_resources` and
  `multipledispatch` are not needed: this folder holds stand-ins of our own (the first is the
  standard library's; the second covers the two ways EAR uses the package).
- Run a generator with this folder and EAR first on the path, in isolated mode:
  `python3 -I tools/ear-oracle/<generator>.py`, the generator putting
  `tools/ear-oracle` and the EAR checkout at the front of `sys.path`.

Checked here: an object at azimuth 30, elevation 10 on 4+5+0 gives M+030 0.89166 and
U+030 0.45271, every other speaker 0.

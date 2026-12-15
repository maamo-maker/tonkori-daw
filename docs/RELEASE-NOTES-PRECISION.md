# Precision policy (13 Dec 2026)

The owner's rule: 32-bit float buffers between processors; 64-bit for filter state and
coefficients, feedback paths, oscillators, time counters and the mix-bus accumulator. Each
choice is proved by a null test: if float32's residue is below −140 dBFS, float stays.
`docs/PRECISION.md` has the full audit table.

## Fixed

- **Delay and Chorus feedback** were stored in a float delay line, which drifted to
  −113.6 dBFS after 10 s at 0.995 feedback. The delay line is now 64-bit (−290.6 dBFS).
- **True-peak meters** (the meters' and loudness's 4× filters) summed in float, off by
  −131.3 and −129.7 dBFS. They are now 64-bit.
- **DSD encoding**: the two interpolators before the modulator summed in float
  (−125.1 dBFS). They are now 64-bit.
- **Sample-rate conversion**: the coefficients were float (−122.8 dBFS). The sums were
  already 64-bit. The coefficients are now 64-bit too.
- **Binaural monitor**: the convolution ran on JUCE's float FFT (−134.0 dBFS on 7.1.4).
  It now runs on Tonkori's own 64-bit FFT (−150.5 dBFS, which is the float output's own
  rounding).
- **Monitor fold-down** summed in float (−126.9 dBFS for 24 channels). It now sums in
  64-bit.

## Built

- Self-test group 128 runs a null test for every item in the policy, on every build.
- `docs/PRECISION.md`: the audit, the reasons for what stays float, and the rule for new
  processors.

## Already right, now proven

- Biquads (EQ, filters, K-weighting) were already 64-bit.
- Reverb, Space, tape echo and dynamics feedback were already 64-bit.
- Oscillator phase and time counters were already 64-bit.
- Every bus and the master already summed in 64-bit.
- Buffers (−156.5 dBFS) and gain ramps (−150.5 dBFS) stay float, as the policy says.

## Deferred

- Nothing in the policy's list. Analysis-only FFTs (displays, pitch, the lag finder) and the
  stem model stay float; `docs/PRECISION.md` says why.

## Dependencies and licences

- No new dependency. The 64-bit FFT is Tonkori's own (`src/engine/Acoustics.h`).
- No engine patch.

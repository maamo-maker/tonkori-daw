"""Reference values for Tonkori Immersive's ambisonics extras (after Build 55, self-test group 78).

With EAR, the BS.2127 reference renderer, writes to tests/immersive/:
- hoa-maxre.txt: HOA decoders with maxRE weighting, mean power normalised (so EAR's maxRE_scale options make no
  difference), "layout order normalisation : row-major matrix of channels x (order + 1)^2". First order: EAR's own
  (HOADecoderDesign maxRE=True). Second and third: EAR's design weighted order by order with EAR's own maxRE
  coefficients (ApproxMaxRECoefficients), then EAR's own mean-power normalisation. EAR at this commit applies its
  first-order weight to every order: scenebased/design.py indexes the coefficients by order twice
  (a_n = ApproxMaxRECoefficients(max(n))[n], then decoder *= a_n[n]); at first order the two agree;
- hoa-mixed.txt: EAR's decoders for the mixed-order sets of FuMa's .amb (3, 5, 6, 7, 8 and 11 channels), the input in
  SN3D, "layout channels : acn ... : row-major matrix of channels x the set's size", the inputs in the listed ACN order;
- hoa-nfc.txt: EAR's near-field compensation filters (hoa.MultipleImpResp: phase only, 1024 taps), one line per
  order, "r1 r2 rate order : 1024 taps".

    python3 -I tools/ear-oracle/gen_hoa_extras.py <path to the EAR checkout>
"""
import os
import sys

sys.dont_write_bytecode = True     # no __pycache__ in the repository
HERE = os.path.dirname(os.path.abspath(__file__))
EAR = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "..", "ebu_adm_renderer")
sys.path[:0] = [HERE, EAR]

import numpy as np  # noqa: E402
from ear.core import bs2051, hoa  # noqa: E402
from ear.core.scenebased.design import HOADecoderDesign  # noqa: E402
from ear.core.metadata_input import HOATypeMetadata  # noqa: E402

HEADER = "# EAR (BSD-3-Clause-Clear) at 5bb17b4278e8e67f24f90efb7a81a8aea7aed4f3; tools/ear-oracle/gen_hoa_extras.py"
LAYOUTS = [("5.1", "0+5+0"), ("7.1.4", "4+7+0"), ("22.2", "9+10+3")]

# FuMa's mixed-order sets (the .amb convention: the channel count names the set), as the ACN channels they hold
MIXED = {
    3: [0, 3, 1],                                    # h:   W X Y
    5: [0, 3, 1, 8, 4],                              # hh:  W X Y U V
    6: [0, 3, 1, 2, 8, 4],                           # fh:  W X Y Z U V
    7: [0, 3, 1, 8, 4, 15, 9],                       # hhh: W X Y U V P Q
    8: [0, 3, 1, 2, 8, 4, 15, 9],                    # fhh: W X Y Z U V P Q
    11: [0, 3, 1, 2, 6, 7, 5, 8, 4, 15, 9],          # ffh: W X Y Z R S T U V P Q
}


def decoder(layout, acn, norm, maxre):
    design = HOADecoderDesign(layout.without_lfe, maxRE=maxre)
    ns, ms = hoa.from_acn(np.array(acn))
    meta = HOATypeMetadata(orders=[int(v) for v in ns], degrees=[int(v) for v in ms], normalization=norm,
                           gains=[1.0] * len(acn), importances=[10] * len(acn))
    d = design.design(meta)
    full = np.zeros((len(layout.channels), len(acn)))
    full[~layout.is_lfe] = d
    return full


def decoder_maxre_by_order(layout, acn, norm):
    """EAR's design without normalisation, each order weighted by EAR's own maxRE coefficient (indexed once), then
    normalised to unit mean power over EAR's design points exactly as scenebased/design.py does."""
    design = HOADecoderDesign(layout.without_lfe, maxRE=False, norm_mean_power=False)
    ns, ms = hoa.from_acn(np.array(acn))
    meta = HOATypeMetadata(orders=[int(v) for v in ns], degrees=[int(v) for v in ms], normalization=norm,
                           gains=[1.0] * len(acn), importances=[10] * len(acn))
    d = design.design(meta)
    d = d * hoa.ApproxMaxRECoefficients(max(ns))[ns]
    points = design.points
    az = -np.arctan2(points[:, 0], points[:, 1])
    el = np.arctan2(points[:, 2], np.hypot(points[:, 0], points[:, 1]))
    K_v = hoa.sph_harm(ns[:, np.newaxis], ms[:, np.newaxis], az[np.newaxis], el[np.newaxis], norm=hoa.norm_functions[norm])
    d = d / np.sqrt(np.mean(np.sum(np.dot(d, K_v) ** 2, axis=0)))
    full = np.zeros((len(layout.channels), len(acn)))
    full[~layout.is_lfe] = d
    return full


def main():
    out_dir = os.path.join(HERE, "..", "..", "tests", "immersive")
    os.makedirs(out_dir, exist_ok=True)

    lines = ["# Tonkori Immersive: HOA decoders with maxRE weighting (first order EAR's own; second and third EAR's design weighted",
             "# order by order with EAR's own coefficients: EAR applies its first-order weight to every order), layout order normalisation : matrix",
             HEADER]
    for tonkori_id, name in LAYOUTS:
        layout = bs2051.get_layout(name)
        for order in (1, 2, 3):
            for norm in ("SN3D", "N3D", "FuMa"):
                acn = list(range((order + 1) ** 2))
                d = decoder(layout, acn, norm, True) if order == 1 else decoder_maxre_by_order(layout, acn, norm)
                if order == 1:
                    assert np.max(np.abs(d - decoder_maxre_by_order(layout, acn, norm))) < 1e-12   # the two agree at first order
                lines.append("%s %d %s : %s" % (tonkori_id, order, norm, " ".join("%.12g" % v for v in d.flatten())))
    with open(os.path.join(out_dir, "hoa-maxre.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")

    lines = ["# Tonkori Immersive: EAR's HOA decoders for FuMa's mixed-order sets (SN3D input), layout channels : acn : matrix", HEADER]
    for tonkori_id, name in LAYOUTS:
        layout = bs2051.get_layout(name)
        for count, acn in sorted(MIXED.items()):
            d = decoder(layout, acn, "SN3D", False)
            lines.append("%s %d : %s : %s" % (tonkori_id, count, " ".join(str(a) for a in acn), " ".join("%.12g" % v for v in d.flatten())))
    with open(os.path.join(out_dir, "hoa-mixed.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")

    lines = ["# Tonkori Immersive: EAR's near-field compensation filters (hoa.MultipleImpResp), r1 r2 rate order : 1024 taps", HEADER]
    for r1, r2, rate in ((1.0, 2.0, 48000), (2.0, 1.0, 48000), (1.5, 3.0, 44100)):
        filters = hoa.MultipleImpResp(np.arange(4), r1, r2, rate)
        for order in range(4):
            lines.append("%r %r %d %d : %s" % (r1, r2, rate, order, " ".join("%.12g" % v for v in filters[order])))
    with open(os.path.join(out_dir, "hoa-nfc.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("done")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Builds src/fx/mics/MicCurves.inc from the published microphone curves in resources/mics/.

Each curve is read as published (frequency in Hz, response in dB), smoothed to 1/24 octave (the usual smoothing
for microphone measurements: it keeps the response's shape and drops the measurement's own ripple), sampled on a
1/24-octave grid from 20 Hz to 20,480 Hz, and set to 0 dB at 1 kHz. Outside the published range the curve goes on
with the slope of its last third of an octave, at most 12 dB further; those grid points are marked as extended.

A sheet sometimes prints a switch setting or an off-axis line only where it leaves the main line (the SM7B's bass
roll-off, the C-38B's low-cut positions). Such a segment is spliced onto its base line: the segment inside its span, the
base outside it. Where an end of the segment meets the base (within 0.5 dB) the two are blended over 1/6 octave, so the
draughtsman's small offset leaves no step; where it does not (a low cut's open end), nothing of the base is used beyond
it, and the curve is extended from the segment's own slope.

Run from the repository root:  python3 tools/mics/make-curves.py
"""
import csv, glob, math, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STEPS = 24                       # points per octave
OCTAVES = 10                     # 20 Hz to 20,480 Hz
F0 = 20.0
N = STEPS * OCTAVES + 1

# (key, file, pattern[, base[, ref]]): the keys MicData.h uses. With a base, the file is a segment spliced onto it. With a
# ref, 0 dB is the ref line's 1 kHz value, not the curve's own: an off-axis line or a switch setting keeps its level
# against the 0 degree line it was printed with.
CURVES = [
    ("soyuz_011_fet_c",        "soyuz/soyuz_011_fet_frequency_response_cardioid.csv",        "cardioid"),
    ("soyuz_013_c",            "soyuz/soyuz_013_fet_frequency_response_cardioid.csv",        "cardioid"),
    ("soyuz_013_h",            "soyuz/soyuz_013_fet_frequency_response_hypercardioid.csv",   "hypercardioid"),
    ("soyuz_013_o",            "soyuz/soyuz_013_fet_frequency_response_omni.csv",            "omni"),
    ("soyuz_017_fet_c",        "soyuz/soyuz_017_fet_frequency_response_cardioid.csv",        "cardioid"),
    ("soyuz_017_tube_c",       "soyuz/soyuz_017_tube_frequency_response_cardioid.csv",       "cardioid"),
    ("soyuz_023_bomblet_c",    "soyuz/soyuz_023_bomblet_frequency_response_cardioid.csv",    "cardioid"),
    ("soyuz_023_malfa_c",      "soyuz/soyuz_023_malfa_frequency_response_cardioid.csv",      "cardioid"),
    ("soyuz_1973_c",           "soyuz/soyuz_1973_frequency_response.csv",                    "cardioid"),
    ("soyuz_silver_17_c",      "soyuz/soyuz_silver_17_frequency_response_cardioid.csv",      "cardioid"),
    ("soyuz_v1_c",             "soyuz/soyuz_v1_frequency_response.csv",                      "cardioid"),
    # Build 68: the classics, digitized from their makers' sheets (tools/mics/digitize/; sources beside each file)
    ("shure_sm57_c",           "shure/shure_sm57_frequency_response_cardioid.csv",           "cardioid"),
    ("shure_sm7b_c",           "shure/shure_sm7b_frequency_response_flat.csv",               "cardioid"),
    ("shure_sm7b_bass_c",      "shure/shure_sm7b_bass_rolloff_segment.csv",                  "cardioid", "shure/shure_sm7b_frequency_response_flat.csv", "shure/shure_sm7b_frequency_response_flat.csv"),
    ("shure_sm7b_presence_c",  "shure/shure_sm7b_presence_segment.csv",                      "cardioid", "shure/shure_sm7b_frequency_response_flat.csv", "shure/shure_sm7b_frequency_response_flat.csv"),
    ("sony_c800g_c",           "sony/sony_c800g_frequency_response_cardioid_0deg.csv",       "cardioid"),
    ("sony_c800g_c90",         "sony/sony_c800g_frequency_response_cardioid_90deg.csv",      "cardioid", "", "sony/sony_c800g_frequency_response_cardioid_0deg.csv"),
    ("sony_c800g_c180",        "sony/sony_c800g_frequency_response_cardioid_180deg.csv",     "cardioid", "", "sony/sony_c800g_frequency_response_cardioid_0deg.csv"),
    ("sony_c800g_o",           "sony/sony_c800g_frequency_response_omni_0deg.csv",           "omni"),
    ("sony_c800g_o90",         "sony/sony_c800g_frequency_response_omni_90deg.csv",          "omni", "", "sony/sony_c800g_frequency_response_omni_0deg.csv"),
    ("sony_c800g_o180",        "sony/sony_c800g_frequency_response_omni_180deg.csv",         "omni", "", "sony/sony_c800g_frequency_response_omni_0deg.csv"),
    ("sony_c38b_c",            "sony/sony_c38b_frequency_response_cardioid_0deg.csv",        "cardioid"),
    ("sony_c38b_c90",          "sony/sony_c38b_frequency_response_cardioid_90deg.csv",       "cardioid", "", "sony/sony_c38b_frequency_response_cardioid_0deg.csv"),
    ("sony_c38b_c180",         "sony/sony_c38b_frequency_response_cardioid_180deg.csv",      "cardioid", "", "sony/sony_c38b_frequency_response_cardioid_0deg.csv"),
    ("sony_c38b_m1_c",         "sony/sony_c38b_m1_segment.csv",                              "cardioid", "sony/sony_c38b_frequency_response_cardioid_0deg.csv", "sony/sony_c38b_frequency_response_cardioid_0deg.csv"),
    ("sony_c38b_v1_c",         "sony/sony_c38b_frequency_response_v1.csv",                   "cardioid", "", "sony/sony_c38b_frequency_response_cardioid_0deg.csv"),
    ("sony_c38b_v2_c",         "sony/sony_c38b_v2_segment.csv",                              "cardioid", "sony/sony_c38b_frequency_response_cardioid_0deg.csv", "sony/sony_c38b_frequency_response_cardioid_0deg.csv"),
    ("sony_c38b_o",            "sony/sony_c38b_frequency_response_omni_0deg.csv",            "omni"),
    ("sony_c38b_o90",          "sony/sony_c38b_omni_90deg_segment.csv",                      "omni", "sony/sony_c38b_frequency_response_omni_0deg.csv", "sony/sony_c38b_frequency_response_omni_0deg.csv"),
    ("sony_c38b_o180",         "sony/sony_c38b_omni_180deg_segment.csv",                     "omni", "sony/sony_c38b_frequency_response_omni_0deg.csv", "sony/sony_c38b_frequency_response_omni_0deg.csv"),
    ("royer_r121_8",           "royer/royer_r121_frequency_response_figure8.csv",            "figure8"),
    ("rca_88a_o",              "rca/rca_88a_frequency_response.csv",                         "omni"),
]

def load(path):
    pts = []
    with open(path, newline="") as f:
        for row in csv.reader(f, delimiter=";"):
            if not row or not row[0][:1].isdigit():
                continue
            pts.append((float(row[0].replace(",", ".")), float(row[1].replace(",", "."))))
    pts.sort()
    return pts

def at_log(pts, f):
    """Linear interpolation in log frequency; None outside the points."""
    lf = math.log2(f)
    for (x0, d0), (x1, d1) in zip(pts, pts[1:]):
        if x0 <= f <= x1:
            return d0 if x1 == x0 else d0 + (lf - math.log2(x0)) / (math.log2(x1) - math.log2(x0)) * (d1 - d0)
    return None

def spliced(seg, base):
    """The segment inside its span, the base outside it; blended over 1/6 octave at an end that meets the base."""
    lo, hi = seg[0][0], seg[-1][0]
    meets_lo = at_log(base, lo) is not None and abs(at_log(base, lo) - seg[0][1]) < 0.5
    meets_hi = at_log(base, hi) is not None and abs(at_log(base, hi) - seg[-1][1]) < 0.5
    out = []
    if meets_lo:
        out += [(f, d) for f, d in base if f < lo]
    for f, d in seg:
        w = 1.0
        if meets_lo: w = min(w, math.log2(f / lo) * 6.0)
        if meets_hi: w = min(w, math.log2(hi / f) * 6.0)
        b = at_log(base, f)
        out.append((f, d if b is None or w >= 1.0 else b + max(0.0, w) * (d - b)))
    if meets_hi:
        out += [(f, d) for f, d in base if f > hi]
    return out

def smoothed(pts, f):
    """The mean of the published dB values within 1/48 octave either side of f (1/24-octave smoothing);
    where no point falls inside, linear interpolation in log frequency."""
    lo, hi = f * 2 ** (-1 / 48), f * 2 ** (1 / 48)
    inside = [d for x, d in pts if lo <= x <= hi]
    if inside:
        return sum(inside) / len(inside)
    lf = math.log2(f)
    for (x0, d0), (x1, d1) in zip(pts, pts[1:]):
        if x0 <= f <= x1:
            t = (lf - math.log2(x0)) / (math.log2(x1) - math.log2(x0))
            return d0 + t * (d1 - d0)
    return None

def grid_of(pts, ref_pts=None):
    lo_f, hi_f = pts[0][0], pts[-1][0]
    g = [F0 * 2 ** (k / STEPS) for k in range(N)]
    v = [None] * N
    for k, f in enumerate(g):
        if lo_f <= f <= hi_f:
            v[k] = smoothed(pts, f)
    inside = [k for k in range(N) if v[k] is not None]
    a, b = inside[0], inside[-1]
    third = STEPS // 3
    # extend below and above with the last third octave's slope, at most 12 dB further
    slope_lo = (v[a + third] - v[a]) / third
    slope_hi = (v[b] - v[b - third]) / third
    for k in range(a - 1, -1, -1):
        v[k] = v[a] - max(-12.0, min(12.0, slope_lo * (a - k)))
    for k in range(b + 1, N):
        v[k] = v[b] + max(-12.0, min(12.0, slope_hi * (k - b)))
    ref = smoothed(ref_pts or pts, 1000.0)            # 0 dB at 1 kHz (of the ref line, where there is one)
    return g, [x - ref for x in v], a, b, lo_f, hi_f

def main():
    out = []
    out.append("// Generated by tools/mics/make-curves.py from the published curves in resources/mics/. Do not edit by hand.")
    out.append("// 1/24-octave grid from 20 Hz (241 points), 0 dB at 1 kHz, smoothed to 1/24 octave; see the script.")
    out.append("")
    for entry in CURVES:
        key, rel, pattern = entry[:3]
        base = entry[3] if len(entry) > 3 else ""
        ref = entry[4] if len(entry) > 4 else ""
        pts = load(os.path.join(ROOT, "resources", "mics", rel))
        if base:
            pts = spliced(pts, load(os.path.join(ROOT, "resources", "mics", base)))
        g, v, a, b, lo_f, hi_f = grid_of(pts, load(os.path.join(ROOT, "resources", "mics", ref)) if ref else None)
        vals = ", ".join(f"{x:.3f}f" for x in v)
        based = f', "resources/mics/{base}"' if base else ""
        out.append(f'inline const Curve {key} {{ "{pattern}", "resources/mics/{rel}", {lo_f:.1f}f, {hi_f:.1f}f, {a}, {b}, {{ {vals} }}{based} }};')
    path = os.path.join(ROOT, "src", "fx", "mics", "MicCurves.inc")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", path, len(CURVES), "curves")

if __name__ == "__main__":
    main()

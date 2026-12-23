#!/usr/bin/env python3
"""Nodaline's shapes: each mode's frequency ratio and how strongly a strike at each point along the shape's strike path
sets it ringing (the mode shape there), written to src/fx/NodalineShapes.h. Run from the repository root:

    python3 tools/nodaline/make_shapes.py

Sources (docs/MINIATURES-STAGE2.md lists them in full):
- Free bar: Euler-Bernoulli beam, free at both ends; roots of cos(b) cosh(b) = 1 (1 : 2.757 : 5.404 : 8.933 ...).
- Tuned bar: a marimba bar's first three modes tuned 1 : 4 : 10 (Yamaha, The Structure of the Marimba); the mode shapes
  are the uniform bar's (an undercut bar's are close to them; Tonkori's approximation).
- Tine: Euler-Bernoulli beam clamped at one end; roots of cos(b) cosh(b) = -1 (1 : 6.267 : 17.55 ...).
- Plate: a thin circular plate with a free edge (Kirchhoff), Poisson's ratio 0.33: roots of the free-edge frequency
  equation (Leissa, Vibration of Plates, NASA SP-160, section 2.1.3); this solver gives 5.262 and 12.244 where Leissa's
  Table 2.5 gives 5.253 and 12.23 for the (2,0) and (3,0) modes.
- Bowl: a 180 mm Tibetan singing bowl, measured (Csound manual, Appendix E, Modal Frequency Ratios: 221, 614, 1145,
  1804, 2577, 3456, 4419 Hz); the shapes up the wall are Rayleigh's inextensional modes of a hemispherical shell,
  (n + cos t) tan^n (t / 2) (Theory of Sound, vol. 1, section 235), n = 2 to 8.
- Bell: a true-harmonic church bell (W. A. Hibbert: hum, prime, tierce, quint, nominal at -2400, -1200, -900, -500 and 0
  cents from the nominal), with the deciem, undeciem and duodeciem above the nominal at 2.5, 2.67 and 3.0 times the
  prime. How strongly a strike sets each partial ringing is Tonkori's own choice (no mode shapes are claimed).
"""
import math, os
import numpy as np
from scipy.optimize import brentq
from scipy.special import jv, iv, jvp, ivp

POINTS = 33          # samples along each strike path
MODES = 8

def roots(fn, count, lo=0.5, hi=40.0, step=0.01):
    out, x = [], lo
    while len(out) < count and x < hi:
        if np.sign(fn(x)) != np.sign(fn(x + step)):
            out.append(brentq(fn, x, x + step))
        x += step
    return out

def normalise(rows):
    """Each mode's shape scaled so its largest value along the whole object is 1."""
    return [list(np.array(r) / max(1e-12, max(abs(v) for v in full))) for r, full in rows]

# ---- beams
def free_beam(b, x):          # x in 0..1 along the bar
    s = (math.cosh(b) - math.cos(b)) / (math.sinh(b) - math.sin(b))
    return (math.cosh(b * x) + math.cos(b * x)) - s * (math.sinh(b * x) + math.sin(b * x))

def clamped_beam(b, x):       # clamped at x = 0
    s = (math.cosh(b) + math.cos(b)) / (math.sinh(b) + math.sin(b))
    return (math.cosh(b * x) - math.cos(b * x)) - s * (math.sinh(b * x) - math.sin(b * x))

fine = np.linspace(0.0, 1.0, 801)

bfree = roots(lambda b: math.cos(b) * math.cosh(b) - 1.0, MODES, lo=1.0)
free_ratios = [(b / bfree[0]) ** 2 for b in bfree]
free_path = np.linspace(0.0, 0.5, POINTS)                  # strike: from the end to the middle
free_rows = [([free_beam(b, x) for x in free_path], [free_beam(b, x) for x in fine]) for b in bfree]
free_shapes = normalise(free_rows)
free_nodes = [[float(fine[i]) for i in range(len(fine) - 1) if np.sign(free_beam(b, fine[i])) != np.sign(free_beam(b, fine[i + 1]))] for b in bfree]

tuned_ratios = [1.0, 4.0, 10.0]
tuned_shapes = free_shapes[:3]
tuned_nodes = free_nodes[:3]

bcl = roots(lambda b: math.cos(b) * math.cosh(b) + 1.0, MODES, lo=1.0)
tine_ratios = [(b / bcl[0]) ** 2 for b in bcl]
tine_path = np.linspace(0.15, 1.0, POINTS)                 # strike: from near the clamp to the tip
tine_rows = [([clamped_beam(b, x) for x in tine_path], [clamped_beam(b, x) for x in fine]) for b in bcl]
tine_shapes = normalise(tine_rows)
tine_nodes = [[float(fine[i]) for i in range(len(fine) - 1) if np.sign(clamped_beam(b, fine[i])) != np.sign(clamped_beam(b, fine[i + 1]))] for b in bcl]

# ---- the free circular plate
NU = 0.33
def plate_eq(lam, n):
    J, I, Jp, Ip = jv(n, lam), iv(n, lam), jvp(n, lam), ivp(n, lam)
    a = lam**2 * J + (1 - NU) * (lam * Jp - n * n * J)
    b = lam**2 * I - (1 - NU) * (lam * Ip - n * n * I)
    c = lam**3 * Jp + (1 - NU) * n * n * (lam * Jp - J)
    d = lam**3 * Ip - (1 - NU) * n * n * (lam * Ip - I)
    return a * d - b * c, a, b

plate = []
for n in range(0, 8):
    xs = np.linspace(0.3, 12.0, 6000)
    ys = [plate_eq(x, n)[0] for x in xs]
    circles = 0
    for i in range(len(xs) - 1):
        if np.sign(ys[i]) != np.sign(ys[i + 1]):
            lam = brentq(lambda v: plate_eq(v, n)[0], xs[i], xs[i + 1])
            if n in (0, 1) and lam < 1.0:
                continue
            _, a, b = plate_eq(lam, n)
            C = -a / b
            plate.append((lam * lam, n, lam, C))
plate.sort()
plate = plate[:MODES]
plate_ratios = [p[0] / plate[0][0] for p in plate]
plate_path = np.linspace(0.0, 1.0, POINTS)                 # strike: from the centre to the edge
def plate_w(p, r):
    _, n, lam, C = p
    return jv(n, lam * r) + C * iv(n, lam * r)
plate_rows = [([plate_w(p, r) for r in plate_path], [plate_w(p, r) for r in fine]) for p in plate]
plate_shapes = normalise(plate_rows)
plate_diameters = [p[1] for p in plate]
plate_circles = [[float(fine[i]) for i in range(1, len(fine) - 1) if np.sign(plate_w(p, fine[i])) != np.sign(plate_w(p, fine[i + 1]))] for p in plate]

# ---- the bowl
bowl_hz = [221, 614, 1145, 1804, 2577, 3456, 4419]
bowl_ratios = [h / bowl_hz[0] for h in bowl_hz]
bowl_path = np.linspace(math.radians(20.0), math.radians(90.0), POINTS)   # strike: low on the wall to the rim
def bowl_w(n, t):
    return (n + math.cos(t)) * math.tan(t / 2.0) ** n
bowl_rows = [([bowl_w(n, t) for t in bowl_path], [bowl_w(n, t) for t in np.linspace(0.0, math.pi / 2, 400)]) for n in range(2, 2 + len(bowl_ratios))]
bowl_shapes = normalise(bowl_rows)

# ---- the bell (relative to the prime; the note is the prime)
bell_ratios = [0.5, 1.0, 2 ** (3 / 12), 2 ** (7 / 12), 2.0, 2.5, 8.0 / 3.0, 3.0]
bell_names = ["hum", "prime", "tierce", "quint", "nominal", "deciem", "undeciem", "duodeciem"]
# Tonkori's weights: at the waist (path 0) the low partials, at the lip (path 1) the nominal and those above it
bell_waist = [0.9, 1.0, 0.7, 0.35, 0.45, 0.2, 0.12, 0.15]
bell_lip   = [0.45, 0.8, 0.9, 0.5, 1.0, 0.7, 0.5, 0.55]
bell_shapes = [[w + (l - w) * u for u in np.linspace(0.0, 1.0, POINTS)] for w, l in zip(bell_waist, bell_lip)]

def arr(v, fmt="{:.6f}"):
    return "{ " + ", ".join(fmt.format(x) for x in v) + " }"

def shape_block(name, label, path, tonic, ratios, shapes, nodes, extra=""):
    m = len(ratios)
    rows = []
    for k in range(MODES):
        rows.append("                " + (arr(shapes[k]) if k < m else arr([0.0] * POINTS)))
    node_rows = []
    for k in range(MODES):
        ns = nodes[k] if (nodes and k < len(nodes)) else []
        ns = (ns + [-1.0] * 8)[:8]
        node_rows.append("                " + arr(ns, "{:.4f}"))
    return f"""        // {label}
        {{ "{name}", "{path}", {m}, {tonic},
            {arr(list(ratios) + [0.0] * (MODES - m))},
            {{{{
{(','+chr(10)).join(rows)}
            }}}},
            {{{{
{(','+chr(10)).join(node_rows)}
            }}}}{extra} }}"""

blocks = [
    shape_block("Free Bar", "a uniform bar free at both ends", "end to middle", 0, free_ratios, free_shapes, free_nodes),
    shape_block("Tuned Bar", "a bar undercut to 1 : 4 : 10", "end to middle", 0, tuned_ratios, tuned_shapes, tuned_nodes),
    shape_block("Tine", "a bar clamped at one end", "clamp to tip", 0, tine_ratios, tine_shapes, tine_nodes),
    shape_block("Plate", "a thin circular plate, its edge free", "centre to edge", 0, plate_ratios, plate_shapes, plate_circles),
    shape_block("Bowl", "a singing bowl", "low on the wall to the rim", 0, bowl_ratios, bowl_shapes, None),
    shape_block("Bell", "a true-harmonic bell (the note is its prime)", "waist to lip", 1, bell_ratios, bell_shapes, None),
]

header = f"""#pragma once
// Generated by tools/nodaline/make_shapes.py: do not edit by hand. Nodaline's shapes: each mode's frequency ratio,
// and each mode's shape along the strike path (POINTS samples, 1 at the mode's largest anywhere on the object), with the
// nodes along the path for the bars and the nodal circles for the plate (-1 where there are no more). Sources are in
// the script and in docs/MINIATURES-STAGE2.md.
#include <array>

namespace tonkori::fx::nodaline
{{
    constexpr int points = {POINTS}, maxModes = {MODES};

    struct ShapeTable
    {{
        const char* name;
        const char* path;            // where the strike runs, Strike 0 to 100
        int modes, tonic;            // how many modes; which one is the note
        std::array<double, maxModes> ratio;
        std::array<std::array<double, points>, maxModes> shape;
        std::array<std::array<double, 8>, maxModes> nodes;
    }};

    // the plate's modes: nodal diameters each
    constexpr std::array<int, maxModes> plateDiameters {arr(plate_diameters + [0] * (MODES - len(plate_diameters)), "{:d}")};
    // the bowl's modes: n (its nodal meridians are 2n)
    constexpr std::array<int, maxModes> bowlOrder {{ 2, 3, 4, 5, 6, 7, 8, 0 }};

    inline const std::array<ShapeTable, 6>& shapes()
    {{
        static const std::array<ShapeTable, 6> s {{{{
{(','+chr(10)).join(blocks)}
        }}}};
        return s;
    }}
}}
"""
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
out = os.path.join(root, "src", "fx", "NodalineShapes.h")
open(out, "w").write(header)
print("free bar", [round(r, 4) for r in free_ratios])
print("tine", [round(r, 4) for r in tine_ratios])
print("plate", [round(r, 4) for r in plate_ratios], "diameters", plate_diameters)
print("bowl", [round(r, 4) for r in bowl_ratios])
print("free bar mode 2 at the middle:", round(free_shapes[1][-1], 6), "mode 1 nodes", [round(v, 4) for v in free_nodes[0]])
print("plate (2,0) at the centre:", round(plate_shapes[0][0], 6))
print("wrote", out)

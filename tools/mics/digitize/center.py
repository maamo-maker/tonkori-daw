"""Centre line of a curve drawn as a filled outline (a stroke converted to a shape).

python3 -I center.py FILE.svg PATHS XCAL YCAL [STEP]

At each x (STEP points apart, default 0.25) the outline's edges are cut by a vertical
line; the crossings pair up top/bottom and the centre of the pair is the curve. Where
several pairs exist the one nearest the last centre is kept. XCAL "x:Hz,..." piecewise
in log frequency, YCAL "y:dB,..." piecewise linear. Prints "frequency_hz;response_db".
"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import svgpaths
from curve import pairs, interp  # same calibration as curve.py


def calx(s):
    c = pairs(s)
    return lambda v: interp(c, v, True)


def caly(s):
    c = pairs(s)
    return lambda v: interp(c, v, False)


def main(a):
    f, ids, xc, yc = a[:4]
    step = float(a[4]) if len(a) > 4 else 0.25
    P = svgpaths.load(f)
    edges = []
    for i in map(int, ids.split(',')):
        for sp in P[i]['subpaths']:
            pts = list(sp)
            if pts[0] != pts[-1]:
                pts.append(pts[0])
            edges += list(zip(pts, pts[1:]))
    xs = [p[0] for e in edges for p in e]
    x0, x1 = min(xs), max(xs)
    fx, fy = calx(xc), caly(yc)
    last = None
    x = x0 + step / 2
    while x < x1:
        cut = []
        for (ax, ay), (bx, by) in edges:
            if (ax <= x < bx) or (bx <= x < ax):
                t = (x - ax) / (bx - ax)
                cut.append(ay + t * (by - ay))
        cut.sort()
        if len(cut) >= 2 and len(cut) % 2 == 0:
            mids = [(cut[k] + cut[k + 1]) / 2 for k in range(0, len(cut), 2)]
            m = mids[0] if last is None else min(mids, key=lambda v: abs(v - last))
            last = m
            print(f"{fx(x):.2f};{fy(m):.3f}")
        x += step


if __name__ == '__main__':
    main(sys.argv[1:])

"""Trace one curve in a raster graph.

python3 -I raster.py IMAGE X0 Y0 X1 Y1 SEEDX SEEDY XCAL YCAL [--stop XPX] [--thr N] [--jump N] [--start XPX]

Box X0..X1, Y0..Y1 is the plot area in pixels. The tracer starts at the seed
point (a pixel on the curve), walks right to --stop (default X1) and left to
--start (default X0). In each column it takes the dark run nearest the last y.
Full-height gridline columns and full-width gridline rows are masked; a column
with no run is skipped and later filled by interpolation. The curve's centre is
the middle of the chosen run. XCAL "px:Hz,..." (log-frequency, piecewise);
YCAL "px:dB,..." (piecewise linear). Prints "frequency_hz;response_db".
"""
import sys, math
from PIL import Image


def cal(spec, logx):
    pts = sorted((float(a), float(b)) for a, b in (p.split(':') for p in spec.split(',')))
    def f(v):
        for i in range(len(pts) - 1):
            (p0, q0), (p1, q1) = pts[i], pts[i + 1]
            if v <= p1 or i == len(pts) - 2:
                t = (v - p0) / (p1 - p0)
                if logx:
                    return 10 ** (math.log10(q0) + t * (math.log10(q1) - math.log10(q0)))
                return q0 + t * (q1 - q0)
    return f


def main(a):
    opts = {}
    pos = []
    i = 0
    while i < len(a):
        if a[i].startswith('--'):
            opts[a[i][2:]] = float(a[i + 1]); i += 2
        else:
            pos.append(a[i]); i += 1
    img, X0, Y0, X1, Y1, SX, SY, XC, YC = pos
    X0, Y0, X1, Y1, SX, SY = map(int, map(float, (X0, Y0, X1, Y1, SX, SY)))
    thr = opts.get('thr', 128)
    jump = opts.get('jump', 6)
    stop = int(opts.get('stop', X1))
    start = int(opts.get('start', X0))
    im = Image.open(img).convert('L')
    W, H = im.size
    px = im.load()
    dark = lambda x, y: px[x, y] < thr
    # gridline masks
    colfrac = {x: sum(dark(x, y) for y in range(Y0, Y1 + 1)) / (Y1 - Y0 + 1) for x in range(X0, X1 + 1)}
    rowfrac = {y: sum(dark(x, y) for x in range(X0, X1 + 1)) / (X1 - X0 + 1) for y in range(Y0, Y1 + 1)}
    gcol = {x for x, f in colfrac.items() if f > 0.6}
    grow = {y for y, f in rowfrac.items() if f > 0.6}
    fx = cal(XC, True)
    fy = cal(YC, False)

    def runs(x):
        out = []
        y = Y0
        while y <= Y1:
            if dark(x, y) and y not in grow:
                s = y
                while y <= Y1 and (dark(x, y) or y in grow):
                    y += 1
                e = y - 1
                # trim gridline rows at the ends
                while s < e and s in grow: s += 1
                while e > s and e in grow: e -= 1
                out.append((s, e))
            y += 1
        return out

    pts = {}
    for direction, lim in ((1, stop), (-1, start)):
        last = SY
        x = SX
        miss = 0
        while (x <= lim if direction > 0 else x >= lim):
            if x in gcol:
                x += direction; continue
            rs = runs(x)
            best = None
            for s, e in rs:
                c = (s + e) / 2
                if abs(c - last) <= jump + miss * 2 and (e - s) < 14:
                    if best is None or abs(c - last) < abs(best - last):
                        best = c
            if best is None:
                miss += 1
                if miss > 12:
                    break
            else:
                miss = 0
                pts[x] = best
                last = best
            x += direction
    for x in sorted(pts):
        print(f"{fx(x):.2f};{fy(pts[x]):.3f}")


if __name__ == '__main__':
    main(sys.argv[1:])

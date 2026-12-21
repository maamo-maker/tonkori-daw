"""Reads a response curve drawn as vector paths in a data sheet (an SVG from pdftocairo) as numbers.
Usage: python3 -I curve.py file.svg PATHS XCAL YCAL [xmin xmax]
  PATHS: comma-separated path numbers from svgpaths.py (their points are pooled)
  XCAL:  gridlines as x:Hz pairs, e.g. 358.8:20,382.3:50,401.0:100 ... (piecewise, in log frequency; drawn grids are
         not always even, so every labelled or countable gridline is used)
  YCAL:  gridlines as y:dB pairs (piecewise linear)
  xmin xmax: optional limits in points
Writes "frequency_hz;response_db" lines to stdout: the path's own points, sorted by frequency, duplicates averaged."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import svgpaths


def pairs(s):
    out = sorted((float(a), float(b)) for a, b in (p.split(':') for p in s.split(',')))
    return out


def interp(cal, v, log):
    # piecewise linear (in log10 of the value when log), extended from the outer two at either end
    pts = [(x, math.log10(y) if log else y) for x, y in cal]
    if v <= pts[0][0]:
        (x0, y0), (x1, y1) = pts[0], pts[1]
    elif v >= pts[-1][0]:
        (x0, y0), (x1, y1) = pts[-2], pts[-1]
    else:
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            if x0 <= v <= x1:
                break
    r = y0 + (v - x0) / (x1 - x0) * (y1 - y0)
    return 10 ** r if log else r


if __name__ == '__main__':
    svg, paths = sys.argv[1], [int(v) for v in sys.argv[2].split(',')]
    xcal, ycal = pairs(sys.argv[3]), pairs(sys.argv[4])
    xmin = float(sys.argv[5]) if len(sys.argv) > 5 else -1e9
    xmax = float(sys.argv[6]) if len(sys.argv) > 6 else 1e9
    all_paths = svgpaths.load(svg)
    rows = {}
    for n in paths:
        for sp in all_paths[n]['subpaths']:
            for x, y in sp:
                if xmin <= x <= xmax:
                    rows.setdefault(round(x, 2), []).append(y)
    print('frequency_hz;response_db')
    for k in sorted(rows):
        print(f"{interp(xcal, k, True):.2f};{interp(ycal, sum(rows[k]) / len(rows[k]), False):.2f}")

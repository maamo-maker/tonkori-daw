"""Draws digitized points back onto a rendered page, to check them by eye.
Usage: python3 -I overlay.py page.png DPI XCAL YCAL X0 Y0 X1 Y1 out.png curve.csv [curve2.csv ...]
(XCAL/YCAL as for curve.py; the crop X0..Y1 is in PDF points; the page was rendered at DPI)"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from curve import pairs
from PIL import Image, ImageDraw

png, dpi = sys.argv[1], float(sys.argv[2])
xcal, ycal = pairs(sys.argv[3]), pairs(sys.argv[4])
cx0, cy0, cx1, cy1 = [float(v) for v in sys.argv[5:9]]
out, csvs = sys.argv[9], sys.argv[10:]
s = dpi / 72.0


def inv(cal, v, log):
    # value -> page coordinate (inverse of curve.interp)
    pts = [(x, math.log10(y) if log else y) for x, y in cal]
    t = math.log10(v) if log else v
    pts_by_val = sorted(pts, key=lambda p: p[1])
    if t <= pts_by_val[0][1]:
        (x0, y0), (x1, y1) = pts_by_val[0], pts_by_val[1]
    elif t >= pts_by_val[-1][1]:
        (x0, y0), (x1, y1) = pts_by_val[-2], pts_by_val[-1]
    else:
        for (x0, y0), (x1, y1) in zip(pts_by_val, pts_by_val[1:]):
            if y0 <= t <= y1:
                break
    return x0 + (t - y0) / (y1 - y0) * (x1 - x0)


img = Image.open(png).convert('RGB')
dr = ImageDraw.Draw(img)
colours = [(255, 0, 0), (0, 160, 255), (0, 200, 0), (255, 140, 0)]
for k, csvp in enumerate(csvs):
    for line in open(csvp).read().splitlines()[1:]:
        f, d = [float(v) for v in line.split(';')]
        X, Y = inv(xcal, f, True) * s, inv(ycal, d, False) * s
        dr.ellipse([X - 1.6, Y - 1.6, X + 1.6, Y + 1.6], fill=colours[k % len(colours)])
img = img.crop((int(cx0 * s), int(cy0 * s), int(cx1 * s), int(cy1 * s)))
img = img.resize((img.width * 2, img.height * 2))
img.save(out)

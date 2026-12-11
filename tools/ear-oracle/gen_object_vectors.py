"""Reference gains for Tonkori Immersive's object renderer (phase 2, self-test group 71).

Renders objects with EAR, the BS.2127 reference renderer, and writes one file per layout to
tests/immersive/objects-<layout>.txt. Run from the repository's root, with EAR checked out at the
commit tools/ear-oracle/README.md pins:

    python3 -I tools/ear-oracle/gen_object_vectors.py <path to the EAR checkout>

Each case is one line: the object's metadata as Tonkori's scene holds it (src/immersive/Scene.h),
a colon, then EAR's direct gains for every channel of the layout, LFE included, in BS.2051's order:

    cart az el dist x y z gain width height depth divergence divergenceRange channelLock
    channelLockMaxDistance screenRef zoneCount [zoneCartesian minX maxX minY maxY minZ maxZ]... : g1 ... gN

Polar zones use minX..maxX for azimuth and minY..maxY for elevation, as Scene.h does. Every input is
rounded to 6 decimals before EAR sees it, so the file holds exactly what was rendered.
"""
import os
import sys

sys.dont_write_bytecode = True     # no __pycache__ in the repository

HERE = os.path.dirname(os.path.abspath(__file__))
EAR = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "..", "ebu_adm_renderer")
sys.path[:0] = [HERE, EAR]

import numpy as np  # noqa: E402
from ear.core import bs2051  # noqa: E402
from ear.core.objectbased.gain_calc import GainCalc  # noqa: E402
from ear.core.metadata_input import ObjectTypeMetadata, ExtraData  # noqa: E402
from ear.fileio.adm.elements import (AudioBlockFormatObjects, ObjectPolarPosition, ObjectCartesianPosition,  # noqa: E402
                                     ChannelLock, ObjectDivergence, CartesianZone, PolarZone)

# Tonkori's preset id -> BS.2051 system name, and how many cases each gets
LAYOUTS = [("5.1", "0+5+0", 500), ("5.1.4", "4+5+0", 500), ("7.1.4", "4+7+0", 500), ("22.2", "9+10+3", 500),
           ("2.0", "0+2+0", 120), ("7.1", "0+7+0", 120), ("9.1.4", "4+9+0", 120)]


def r6(v):
    return float(round(float(v), 6))


def fmt(v):
    return format(float(v), ".17g")


class Case(object):
    def __init__(self, cart=False):
        self.cart = cart
        self.az, self.el, self.dist = 0.0, 0.0, 1.0
        self.x, self.y, self.z = 0.0, 1.0, 0.0
        self.gain = 1.0
        self.width = self.height = self.depth = 0.0
        self.div, self.div_range = 0.0, (45.0 if not cart else 0.0)
        self.lock, self.lock_max = False, 2.0
        self.screen_ref = False
        self.zones = []          # (cartesian, minX, maxX, minY, maxY, minZ, maxZ)

    def rounded(self):
        for k in ("az", "el", "dist", "x", "y", "z", "gain", "width", "height", "depth", "div", "div_range", "lock_max"):
            setattr(self, k, r6(getattr(self, k)))
        self.zones = [tuple([z[0]] + [r6(v) for v in z[1:]]) for z in self.zones]
        return self

    def block_format(self):
        if self.cart:
            pos = ObjectCartesianPosition(X=self.x, Y=self.y, Z=self.z)
        else:
            pos = ObjectPolarPosition(azimuth=self.az, elevation=self.el, distance=self.dist)
        kw = dict(position=pos, cartesian=self.cart, gain=self.gain, width=self.width, height=self.height,
                  depth=self.depth, screenRef=self.screen_ref)
        if self.div > 0:
            kw["objectDivergence"] = (ObjectDivergence(value=self.div, positionRange=self.div_range) if self.cart
                                      else ObjectDivergence(value=self.div, azimuthRange=self.div_range))
        if self.lock:
            kw["channelLock"] = ChannelLock(maxDistance=self.lock_max)
        zones = []
        for c, x0, x1, y0, y1, z0, z1 in self.zones:
            zones.append(CartesianZone(minX=x0, maxX=x1, minY=y0, maxY=y1, minZ=z0, maxZ=z1) if c
                         else PolarZone(minAzimuth=x0, maxAzimuth=x1, minElevation=y0, maxElevation=y1))
        kw["zoneExclusion"] = zones
        return AudioBlockFormatObjects(**kw)

    def line(self, gains):
        head = [int(self.cart), self.az, self.el, self.dist, self.x, self.y, self.z, self.gain, self.width, self.height,
                self.depth, self.div, self.div_range, int(self.lock), self.lock_max, int(self.screen_ref), len(self.zones)]
        for z in self.zones:
            head += [int(z[0])] + list(z[1:])
        return " ".join(str(v) if isinstance(v, int) else fmt(v) for v in head) + " : " + " ".join("%.9f" % g for g in gains)


def cases_for(layout, count, rng):
    speakers = [c for c in layout.channels if not c.is_lfe]
    out = []

    def polar(az=None, el=None, dist=1.0):
        c = Case(False)
        c.az = rng.uniform(-180, 180) if az is None else az
        if el is None:
            el = rng.choice([rng.uniform(-90, 90), rng.uniform(-10, 40), rng.choice([0.0, 30.0, -30.0, 90.0])])
        c.el, c.dist = el, dist
        return c

    def cart():
        c = Case(True)
        if rng.random() < 0.2:      # on the cube's grid, where speakers sit
            c.x, c.y, c.z = rng.choice([-1.0, 0.0, 1.0], 3)
        else:
            c.x, c.y, c.z = rng.uniform(-1, 1, 3)
        return c

    def polar_zone():
        a0 = rng.uniform(-180, 180)
        e0 = rng.uniform(-90, 60)
        return (False, a0, a0 + rng.uniform(5, 200), e0, e0 + rng.uniform(5, 90), 0.0, 0.0)

    def cart_zone():
        lo = rng.uniform(-1.2, 0.8, 3)
        hi = lo + rng.uniform(0.1, 1.5, 3)
        return (True, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2])

    # an object on each speaker
    for s in speakers:
        out.append(polar(s.polar_position.azimuth, s.polar_position.elevation))

    kinds = (["point"] * 22 + ["near"] * 6 + ["extent"] * 14 + ["diverge"] * 8 + ["zone"] * 8 + ["lock"] * 4 + ["gain"] * 2
             + ["screen"] * 3 + ["cpoint"] * 16 + ["cextent"] * 8 + ["cdiverge"] * 4 + ["czone"] * 6 + ["clock"] * 4
             + ["cscreen"] * 2 + ["mix"] * 6 + ["cmix"] * 4)
    while len(out) < count:
        k = rng.choice(kinds)
        if k == "point":
            c = polar()
        elif k == "near":
            c = polar(dist=rng.choice([0.0, rng.uniform(0, 1)]))
        elif k == "extent":
            c = polar(dist=rng.choice([1.0, rng.uniform(0.2, 1)]))
            c.width = rng.choice([rng.uniform(0, 30), rng.uniform(0, 360), 360.0])
            c.height = rng.choice([0.0, rng.uniform(0, 30), rng.uniform(0, 180)])
            if rng.random() < 0.3:
                c.depth = rng.uniform(0, 1)
        elif k == "diverge":
            c = polar()
            c.div, c.div_range = rng.uniform(0, 1), rng.uniform(0, 180)
        elif k == "zone":
            c = polar()
            c.zones = [polar_zone() if rng.random() < 0.6 else cart_zone() for _ in range(rng.integers(1, 3))]
        elif k == "lock":
            c = polar()
            c.lock, c.lock_max = True, rng.choice([2.0, rng.uniform(0, 2)])
        elif k == "gain":
            c = polar()
            c.gain = rng.uniform(0, 2)
        elif k == "screen":
            c = polar()
            c.screen_ref = True
        elif k == "cpoint":
            c = cart()
        elif k == "cextent":
            c = cart()
            c.width, c.height, c.depth = [rng.choice([0.0, rng.uniform(0, 0.3), rng.uniform(0, 1)]) for _ in range(3)]
        elif k == "cdiverge":
            c = cart()
            c.div, c.div_range = rng.uniform(0, 1), rng.uniform(0, 1)
        elif k == "czone":
            c = cart()
            c.zones = [cart_zone() for _ in range(rng.integers(1, 3))]
        elif k == "clock":
            c = cart()
            c.lock, c.lock_max = True, rng.choice([2.0, rng.uniform(0, 2)])
        elif k == "cscreen":
            c = cart()
            c.screen_ref = True
        elif k == "mix":
            c = polar(dist=rng.uniform(0.3, 1))
            c.width, c.height = rng.uniform(0, 120), rng.uniform(0, 60)
            c.div, c.div_range = rng.uniform(0, 1), rng.uniform(0, 90)
            if rng.random() < 0.5:
                c.zones = [polar_zone()]
            if rng.random() < 0.3:
                c.lock = True
            c.gain = rng.uniform(0.5, 1.5)
        else:
            c = cart()
            c.width, c.height, c.depth = rng.uniform(0, 0.6, 3)
            c.div, c.div_range = rng.uniform(0, 1), rng.uniform(0, 0.5)
            if rng.random() < 0.5:
                c.zones = [cart_zone()]
            if rng.random() < 0.3:
                c.lock = True
        out.append(c)
    return [c.rounded() for c in out[:count]]


def write_conversions(out_dir):
    """BS.2127 section 10, both ways, position and extent: tests/immersive/conversion.txt.
    Lines "c x y z xs ys zs : az el dist width height depth" and "p az el dist width height depth : x y z xs ys zs"."""
    from ear.core.objectbased.conversion import extent_cart_to_polar, extent_polar_to_cart
    rng = np.random.default_rng(20261211 + 100)
    lines = ["# Tonkori Immersive phase 2: EAR's conversions between polar and Cartesian (BS.2127 section 10)",
             "# EAR (BSD-3-Clause-Clear) at 5bb17b4278e8e67f24f90efb7a81a8aea7aed4f3; tools/ear-oracle/gen_object_vectors.py"]
    for i in range(300):
        x, y, z = [r6(v) for v in (rng.choice([-1.0, 0.0, 1.0], 3) if i % 7 == 0 else rng.uniform(-1, 1, 3))]
        xs, ys, zs = [r6(v) for v in (rng.uniform(0, 1, 3) if i % 3 else (0.0, 0.0, 0.0))]
        out = extent_cart_to_polar(x, y, z, xs, ys, zs)
        lines.append("c " + " ".join(fmt(v) for v in (x, y, z, xs, ys, zs)) + " : " + " ".join("%.12g" % v for v in out))
    for i in range(300):
        az, el, d = r6(rng.uniform(-180, 180)), r6(rng.choice([rng.uniform(-90, 90), rng.uniform(-30, 30)])), r6(rng.uniform(0, 1))
        w, h, dp = [r6(v) for v in (rng.uniform(0, 360), rng.uniform(0, 360), rng.uniform(0, 1))] if i % 3 else (0.0, 0.0, 0.0)
        out = extent_polar_to_cart(az, el, d, w, h, dp)
        lines.append("p " + " ".join(fmt(v) for v in (az, el, d, w, h, dp)) + " : " + " ".join("%.12g" % v for v in out))
    path = os.path.join(out_dir, "conversion.txt")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(path, len(lines) - 2)


def main():
    out_dir = os.path.join(HERE, "..", "..", "tests", "immersive")
    os.makedirs(out_dir, exist_ok=True)
    write_conversions(out_dir)
    for seed, (tonkori_id, name, count) in enumerate(LAYOUTS):
        layout = bs2051.get_layout(name)
        gc = GainCalc(layout)
        rng = np.random.default_rng(20261211 + seed)
        lines = ["# Tonkori Immersive phase 2: EAR's object gains on %s (%s), %d cases" % (tonkori_id, name, count),
                 "# EAR (BSD-3-Clause-Clear) at 5bb17b4278e8e67f24f90efb7a81a8aea7aed4f3; tools/ear-oracle/gen_object_vectors.py",
                 "# channels: " + " ".join(layout.channel_names)]
        for c in cases_for(layout, count, rng):
            g = gc.render(ObjectTypeMetadata(block_format=c.block_format(), extra_data=ExtraData())).direct
            lines.append(c.line(g))
        path = os.path.join(out_dir, "objects-%s.txt" % tonkori_id)
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
        print(path, len(lines) - 3)


if __name__ == "__main__":
    main()

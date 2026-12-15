# The eight Tonkori microphone bodies. Each stands at (x, y) with its base at z.
import math, bpy
from lib import *

class M:
    """The shared material set (one light, consistent finishes)."""
    def __init__(self):
        self.nickel   = brushed("nickel", (0.80, 0.80, 0.78), rough=0.22, aniso=0.5)
        self.brass    = brushed("brass", (0.86, 0.68, 0.38), rough=0.26, aniso=0.55)
        self.champ    = brushed("champagne", (0.84, 0.74, 0.55), rough=0.3, aniso=0.5)
        self.graphite = brushed("graphite", (0.16, 0.165, 0.17), rough=0.34, aniso=0.4)
        self.black    = mat("black anodized", (0.02, 0.02, 0.022), metal=0.6, rough=0.42)
        self.lacquer  = mat("black lacquer", (0.012, 0.012, 0.014), rough=0.12, coat=1.0)
        self.ceramic  = mat("pale ceramic", (0.82, 0.80, 0.76), rough=0.38, coat=0.3)
        self.garnet   = brushed("garnet anodized", (0.30, 0.03, 0.05), rough=0.3, aniso=0.35)
        self.chrome   = mat("chrome", (0.9, 0.9, 0.9), metal=1.0, rough=0.06)
        self.gold     = mat("sputtered gold", (1.0, 0.76, 0.33), metal=1.0, rough=0.12)
        self.wire_n   = mat("nickel wire", (0.78, 0.78, 0.76), metal=1.0, rough=0.25)
        self.wire_g   = mat("gilt wire", (0.86, 0.72, 0.46), metal=1.0, rough=0.28)
        self.wire_k   = mat("black wire", (0.03, 0.03, 0.03), metal=0.7, rough=0.35)
        self.silk     = fabric("inner silk", (0.035, 0.032, 0.03))
        self.foam     = fabric("foam", (0.018, 0.018, 0.02))
        self.ebony    = mat("ebony", (0.025, 0.018, 0.014), rough=0.3, coat=0.6)
        self.ink      = mat("engraving", (0.06, 0.055, 0.05), metal=0.3, rough=0.5)
        self.ink_lt   = mat("engraving light", (0.85, 0.84, 0.8), metal=0.6, rough=0.3)
        self.azure    = mat("azure lamp", (0.2, 0.55, 1.0), emit=(0.25, 0.6, 1.0), emit_str=6.0)
        self.rubber   = mat("rubber", (0.03, 0.03, 0.03), rough=0.7)
        self.steel    = brushed("stand steel", (0.42, 0.42, 0.43), rough=0.3, aniso=0.5)

def stand(x, y, z, h, m, r=0.0095):
    """A short turned-steel post and a heavy round foot, as on a desk stand."""
    cyl(0.055, 0.012, z, m.graphite, x=x, y=y, bevel=0.0015)
    ring_knurl(0.0125, 0.008, z + 0.012, m.steel, teeth=120, x=x, y=y)
    cyl(r * 0.55, h, z + 0.02, m.steel, x=x, y=y, bevel=0.0003)
    return z + 0.02 + h

def amber(x, y, z, m):
    """Warm tube large-diaphragm: champagne body, gilt round basket, knurled collar."""
    z = stand(x, y, z, 0.05, m)
    cyl(0.017, 0.012, z, m.champ, x=x, y=y)                       # connector shell
    ring_knurl(0.0205, 0.006, z + 0.012, m.brass, x=x, y=y)
    cyl(0.0285, 0.15, z + 0.018, m.champ, x=x, y=y, bevel=0.0012)  # body
    plate_on_cylinder(0.0285, z + 0.11, 0.022, 0.009, m.brass, m.ink, "AMBER", x=x, y=y, sub="TK-AM 01")
    cyl(0.0295, 0.004, z + 0.168, m.brass, x=x, y=y)               # trim ring
    ring_knurl(0.031, 0.007, z + 0.172, m.brass, teeth=200, x=x, y=y)
    head = z + 0.179
    cyl(0.0275, 0.05, head, m.silk, x=x, y=y)                      # inner silk
    grille_shell(0.0305, 0.045, head, 0.028, m.wire_g, x=x, y=y)
    disc(0.0165, head + 0.035, m.gold, x=x, y=y - 0.0005).rotation_euler = (math.pi / 2, 0, 0)
    return head + 0.075

def mica(x, y, z, m):
    """Airy modern tube: graphite body, a finned cooling collar, an azure pilot ring."""
    z = stand(x, y, z, 0.04, m)
    cyl(0.026, 0.14, z, m.graphite, x=x, y=y, bevel=0.0015)
    plate_on_cylinder(0.026, z + 0.095, 0.02, 0.008, m.black, m.ink_lt, "MICA", x=x, y=y, sub="TK-MI 02")
    cyl(0.0262, 0.0018, z + 0.03, m.azure, x=x, y=y, bevel=0.0)    # pilot ring
    for k in range(9):                                            # cooling fins
        cyl(0.0305, 0.0016, z + 0.142 + k * 0.0032, m.nickel, x=x, y=y, bevel=0.0003)
        cyl(0.0255, 0.0016, z + 0.1436 + k * 0.0032, m.black, x=x, y=y, bevel=0.0)
    head = z + 0.172
    cyl(0.0245, 0.052, head, m.silk, x=x, y=y)
    grille_shell(0.0285, 0.05, head, 0.0, m.wire_k, x=x, y=y, flat_top=True)
    cyl(0.0288, 0.004, head + 0.05, m.graphite, x=x, y=y, bevel=0.0012)  # flat cap
    disc(0.0155, head + 0.026, m.gold, x=x, y=y - 0.0004).rotation_euler = (math.pi / 2, 0, 0)
    return head + 0.056

def quartz(x, y, z, m):
    """Flat small cardioid: a nickel pencil with rear vents and a fine front screen."""
    z = stand(x, y, z, 0.11, m, r=0.007)
    cyl(0.0105, 0.105, z, m.nickel, x=x, y=y, bevel=0.0006)
    plate_on_cylinder(0.0105, z + 0.07, 0.0115, 0.0055, m.black, m.ink_lt, "QUARTZ", x=x, y=y)
    ring_knurl(0.0112, 0.004, z + 0.105, m.nickel, teeth=120, x=x, y=y)
    head = z + 0.109
    cyl(0.0108, 0.024, head, m.nickel, x=x, y=y, bevel=0.0006)
    for k in range(8):                                            # rear vents
        a = 2 * math.pi * k / 8
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x + 0.0106 * math.cos(a), y + 0.0106 * math.sin(a), head + 0.012))
        v = bpy.context.object; v.scale = (0.0028, 0.0028, 0.007); v.rotation_euler = (0, 0, a); assign(v, m.black)
    grille_shell(0.0108, 0.004, head + 0.024, 0.0, m.wire_n, around=72, x=x, y=y, flat_top=True)
    disc(0.0106, head + 0.028, m.wire_n, thick=0.0006, x=x, y=y)
    return head + 0.03

def selenite(x, y, z, m):
    """Measurement-clean pressure omni: pale ceramic pencil, a slim nickel capsule head."""
    z = stand(x, y, z, 0.12, m, r=0.007)
    cyl(0.0095, 0.1, z, m.ceramic, x=x, y=y, bevel=0.0008)
    plate_on_cylinder(0.0095, z + 0.065, 0.011, 0.005, m.nickel, m.ink, "SELENITE", x=x, y=y)
    cyl(0.0085, 0.012, z + 0.1, m.nickel, x=x, y=y, bevel=0.0004)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=0.0092, location=(x, y, z + 0.117))
    s = bpy.context.object; s.scale = (1, 1, 0.75); smooth(assign(s, m.silk), 0)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=0.0097, location=(x, y, z + 0.117))
    g = bpy.context.object; g.scale = (1, 1, 0.75); assign(g, m.wire_n)
    wf = g.modifiers.new("wire", 'WIREFRAME'); wf.thickness = 0.00022
    return z + 0.125

def flint(x, y, z, m):
    """Focused short shotgun: a matte tube with interference slots, in a suspension cradle."""
    z = stand(x, y, z, 0.006, m)
    zc = z + 0.03
    for dx in (-0.045, 0.045):                                    # cradle rings and cords
        bpy.ops.mesh.primitive_torus_add(major_radius=0.02, minor_radius=0.0022, location=(x + dx, y, zc), rotation=(0, math.pi / 2, 0))
        smooth(assign(bpy.context.object, m.black), 0)
        for a in range(4):
            ang = a * math.pi / 2 + math.pi / 4
            bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=0.0009, depth=0.011, location=(x + dx, y + 0.0145 * math.cos(ang), zc + 0.0145 * math.sin(ang)), rotation=(ang + math.pi / 2, 0, 0))
            assign(bpy.context.object, m.rubber)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z + 0.006)); b = bpy.context.object; b.scale = (0.11, 0.008, 0.006); smooth(assign(b, m.black), 0.001)
    for dx in (-0.045, 0.045):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x + dx, y, z + 0.016)); c = bpy.context.object; c.scale = (0.004, 0.006, 0.02); smooth(assign(c, m.black), 0.0008)
    L = 0.2
    bpy.ops.mesh.primitive_cylinder_add(vertices=96, radius=0.0098, depth=L, location=(x + 0.01, y, zc), rotation=(0, math.pi / 2, 0))
    smooth(assign(bpy.context.object, m.black), 0.0008)
    for k in range(9):                                            # interference slots
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x - 0.07 + k * 0.012, y - 0.0094, zc))
        s = bpy.context.object; s.scale = (0.007, 0.002, 0.0026); smooth(assign(s, m.silk), 0.0006)
    bpy.ops.mesh.primitive_cylinder_add(vertices=96, radius=0.0101, depth=0.006, location=(x - 0.093, y, zc), rotation=(0, math.pi / 2, 0))
    smooth(assign(bpy.context.object, m.wire_k), 0.0004)
    text("FLINT", 0.0052, (x + 0.06, y - 0.0099, zc), (math.pi / 2, 0, 0), m.ink_lt, spacing=1.3)
    return zc + 0.02

def basalt(x, y, z, m):
    """Dark, dense broadcast dynamic: a long body in a fork, knurled locks, a foam front."""
    z = stand(x, y, z, 0.03, m)
    zc = z + 0.075
    for dx in (-0.038, 0.038):                                     # fork arms
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x + dx, y, z + 0.04)); a = bpy.context.object
        a.scale = (0.006, 0.014, 0.08); smooth(assign(a, m.graphite), 0.0015)
        bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.009, depth=0.008, location=(x + dx * 1.18, y, zc), rotation=(0, math.pi / 2, 0))
        smooth(assign(bpy.context.object, m.steel), 0.0006)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z + 0.003)); f = bpy.context.object; f.scale = (0.082, 0.014, 0.006); smooth(assign(f, m.graphite), 0.0015)
    # body: lying back-to-front toward the camera, tilted up a little
    tilt = math.radians(12)
    bpy.ops.mesh.primitive_cylinder_add(vertices=128, radius=0.031, depth=0.1, location=(x, y + 0.02, zc), rotation=(math.pi / 2 - tilt, 0, 0))
    smooth(assign(bpy.context.object, m.black), 0.002)
    bpy.ops.mesh.primitive_cylinder_add(vertices=128, radius=0.0325, depth=0.006, location=(x, y - 0.03, zc - 0.006), rotation=(math.pi / 2 - tilt, 0, 0))
    smooth(assign(bpy.context.object, m.nickel), 0.0006)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=0.034, location=(x, y - 0.052, zc - 0.011))
    fm = bpy.context.object; fm.scale = (1, 0.75, 1); fm.rotation_euler = (-tilt, 0, 0); smooth(assign(fm, m.foam), 0)
    text("BASALT", 0.0062, (x, y - 0.0185, zc - 0.03), (math.pi / 2, 0, 0), m.ink_lt, spacing=1.3)
    return zc + 0.04

def jet(x, y, z, m):
    """Smooth big ribbon: a slim lacquered column with ebony cheeks and a bright louvred front."""
    z = stand(x, y, z, 0.03, m)
    zc = z + 0.12
    for dx in (-0.034, 0.034):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x + dx, y, z + 0.06)); a = bpy.context.object
        a.scale = (0.005, 0.012, 0.13); smooth(assign(a, m.chrome), 0.0015)
        bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.008, depth=0.006, location=(x + dx * 1.16, y, zc), rotation=(0, math.pi / 2, 0))
        smooth(assign(bpy.context.object, m.chrome), 0.0006)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z + 0.003)); f = bpy.context.object; f.scale = (0.074, 0.012, 0.006); smooth(assign(f, m.chrome), 0.0015)
    W, H, D = 0.052, 0.19, 0.03
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, zc)); body = bpy.context.object
    body.scale = (W, D, H); smooth(assign(body, m.lacquer), 0.01)
    for dx in (-W / 2 - 0.0015, W / 2 + 0.0015):                     # ebony cheeks
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x + dx, y, zc)); c = bpy.context.object
        c.scale = (0.004, D * 0.92, H * 0.96); smooth(assign(c, m.ebony), 0.0018)
    for k in range(15):                                             # louvres
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x - 0.0182 + k * 0.0026, y - D / 2 - 0.0004, zc))
        l = bpy.context.object; l.scale = (0.0009, 0.0016, H * 0.78); smooth(assign(l, m.chrome), 0.0003)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y - D / 2 + 0.0004, zc)); r = bpy.context.object
    r.scale = (0.04, 0.001, H * 0.8); assign(r, m.silk)
    text("JET", 0.0075, (x, y - D / 2 - 0.0005, zc - H * 0.46), (math.pi / 2, 0, 0), m.ink_lt, spacing=1.6)
    return zc + H / 2

def garnet(x, y, z, m):
    """A ribbon with a front only: a burgundy cylinder with a slotted cap."""
    z = stand(x, y, z, 0.09, m)
    cyl(0.0195, 0.11, z, m.garnet, x=x, y=y, bevel=0.0012)
    plate_on_cylinder(0.0195, z + 0.07, 0.016, 0.007, m.nickel, m.ink, "GARNET", x=x, y=y)
    ring_knurl(0.0205, 0.005, z + 0.11, m.nickel, teeth=150, x=x, y=y)
    head = z + 0.115
    cyl(0.0185, 0.038, head, m.silk, x=x, y=y)
    grille_shell(0.0202, 0.036, head, 0.0, m.wire_n, around=96, pitch=0.0018, wire=0.0005, x=x, y=y, flat_top=True)
    cyl(0.0204, 0.003, head + 0.036, m.garnet, x=x, y=y, bevel=0.0009)
    return head + 0.04

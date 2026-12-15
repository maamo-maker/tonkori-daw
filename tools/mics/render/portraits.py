# Portraits for Lapidary's window: one original Tonkori body per model, drawn to its published length and diameter.
import sys, math, bpy
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import *
import mics

def finish(name, base, rough=0.3, metal=1.0, coat=0.0, aniso=0.45):
    m = brushed(name, base, rough=rough, aniso=aniso)
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Metallic"].default_value = metal
    try: b.inputs["Coat Weight"].default_value = coat
    except KeyError: pass
    return m

def shockmount(z, r, m):
    """A suspension: two rings around the body on elastic cords, from a yoke on the stand."""
    for dz in (0.0, 0.045):
        bpy.ops.mesh.primitive_torus_add(major_radius=r + 0.012, minor_radius=0.0018, location=(0, 0, z + dz))
        smooth(assign(bpy.context.object, m.black), 0)
        bpy.ops.mesh.primitive_torus_add(major_radius=r + 0.0015, minor_radius=0.0012, location=(0, 0, z + dz))
        smooth(assign(bpy.context.object, m.black), 0)
        for k in range(4):
            a = k * math.pi / 2 + math.pi / 4
            bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=0.0008, depth=0.012, location=((r + 0.0065) * math.cos(a), (r + 0.0065) * math.sin(a), z + dz), rotation=(0, math.pi / 2, a))
            assign(bpy.context.object, m.rubber)
    for dx in (-(r + 0.012), r + 0.012):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(dx, 0, z + 0.0225)); c = bpy.context.object
        c.scale = (0.003, 0.006, 0.05); smooth(assign(c, m.black), 0.0008)

def ldc(m, L, D, body_m, grille_m, name, sub, dome=True, trim=None, short=False):
    """A side-address large-diaphragm body: L and D in metres (published length and diameter)."""
    r = D / 2
    z = mics.stand(0, 0, 0, 0.03, m)
    shockmount(z + 0.01, r, m)
    head_h = min(0.065, L * (0.42 if short else 0.28))
    body_h = L - head_h - (r * 0.6 if dome else 0.004)
    cyl(r * 0.7, 0.012, z, body_m)                                        # connector
    ring_knurl(r * 0.78, 0.006, z + 0.012, trim or m.nickel)
    cyl(r, body_h, z + 0.018, body_m, bevel=0.0012)
    plate_on_cylinder(r, z + 0.018 + body_h * 0.62, 0.02, 0.0085, trim or m.nickel, m.ink, name, sub=sub)
    head = z + 0.018 + body_h
    ring_knurl(r + 0.0012, 0.006, head, trim or m.nickel, teeth=200)
    head += 0.006
    cyl(r * 0.92, head_h, head, m.silk)
    grille_shell(r + 0.0008, head_h, head, r * 0.6 if dome else 0.0, grille_m, flat_top=not dome)
    if not dome:
        cyl(r + 0.001, 0.004, head + head_h, body_m, bevel=0.0012)
    disc(r * 0.58, head + head_h * 0.55, m.gold, y=-0.0006).rotation_euler = (math.pi / 2, 0, 0)
    return head + head_h + (r * 0.6 if dome else 0.004)

def sdc(m, L, D, body_m, name, three_heads=False):
    """A small-diaphragm pencil on a clip: L and D in metres."""
    r = D / 2
    z = mics.stand(0, 0, 0, 0.11, m, r=0.007)
    bpy.ops.mesh.primitive_torus_add(major_radius=r + 0.003, minor_radius=0.0022, location=(0, 0, z + 0.02))   # the clip
    smooth(assign(bpy.context.object, m.black), 0)
    cyl(r, L - 0.026, z, body_m, bevel=0.0007)
    plate_on_cylinder(r, z + (L - 0.026) * 0.6, min(0.014, D * 0.9), 0.0055, m.nickel, m.ink, name)
    head = z + L - 0.026
    ring_knurl(r + 0.0006, 0.004, head, m.nickel, teeth=120)
    cyl(r + 0.0002, 0.018, head + 0.004, m.nickel, bevel=0.0005)
    for k in range(6):
        a = 2 * math.pi * k / 6
        bpy.ops.mesh.primitive_cube_add(size=1, location=((r + 0.0002) * math.cos(a), (r + 0.0002) * math.sin(a), head + 0.013))
        v = bpy.context.object; v.scale = (0.0025, 0.0025, 0.006); v.rotation_euler = (0, 0, a); assign(v, m.black)
    grille_shell(r + 0.0002, 0.004, head + 0.022, 0.0, m.wire_n, around=72, flat_top=True)
    disc(r, head + 0.026, m.wire_n, thick=0.0006)
    if three_heads:                                                       # the two spare heads beside it, on the floor
        for dx, rot in ((0.045, 0.3), (0.072, -0.2)):
            bpy.ops.mesh.primitive_cylinder_add(vertices=96, radius=r + 0.0002, depth=0.026, location=(dx, -0.02, r + 0.0002), rotation=(0, math.pi / 2, rot))
            smooth(assign(bpy.context.object, m.nickel), 0.0005)
    return head + 0.026

def flat_dynamic(m, L, W, T, body_m, name):
    """A broadcast dynamic with a flat body (published length, width and thickness), end-address, on a yoke."""
    z = mics.stand(0, 0, 0, 0.03, m)
    zc = z + 0.02 + L / 2
    for dx in (-(W / 2 + 0.006), W / 2 + 0.006):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(dx, 0, z + 0.05)); a = bpy.context.object
        a.scale = (0.005, 0.012, 0.1); smooth(assign(a, m.graphite), 0.0015)
        bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.008, depth=0.007, location=(dx * 1.12, 0, z + 0.07), rotation=(0, math.pi / 2, 0))
        smooth(assign(bpy.context.object, m.steel), 0.0006)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, z + 0.003)); f = bpy.context.object; f.scale = (W + 0.024, 0.012, 0.006); smooth(assign(f, m.graphite), 0.0015)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, zc)); b = bpy.context.object
    b.scale = (W, T, L - 0.045); smooth(assign(b, body_m), 0.006)
    top = zc + (L - 0.045) / 2
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, top + 0.0225)); g = bpy.context.object
    g.scale = (W * 0.98, T * 0.98, 0.045); smooth(assign(g, m.silk), 0.006)
    for k in range(14):                                                    # louvres across the grille
        bpy.ops.mesh.primitive_cube_add(size=1, location=(0, -T * 0.49 - 0.0004, top + 0.004 + k * 0.003))
        l = bpy.context.object; l.scale = (W * 0.9, 0.001, 0.0011); smooth(assign(l, m.nickel), 0.0003)
    text(name, 0.006, (0, -T / 2 - 0.0005, zc - 0.03), (math.pi / 2, 0, 0), m.ink_lt, spacing=1.4)
    return top + 0.045

def reference(m):
    """A measurement capsule: a slim matte tube with a fine tip."""
    z = mics.stand(0, 0, 0, 0.16, m, r=0.006)
    cyl(0.0065, 0.13, z, m.black, bevel=0.0005)
    cyl(0.0045, 0.02, z + 0.13, m.nickel, bevel=0.0004)
    grille_shell(0.0047, 0.004, z + 0.15, 0.0, m.wire_n, around=48, flat_top=True)
    text("REFERENCE", 0.0035, (0, -0.0068, z + 0.08), (math.pi / 2, 0, math.pi / 2), m.ink_lt, spacing=1.3)
    return z + 0.155

def build(model, out, res=(520, 720), samples=64):
    reset()
    m = mics.M()
    sc = bpy.context.scene
    floor = mat("floor", (0.025, 0.026, 0.028), rough=0.45)
    bpy.ops.mesh.primitive_plane_add(size=4, location=(0, 0.5, 0)); assign(bpy.context.object, floor)
    bpy.ops.mesh.primitive_cylinder_add(vertices=128, radius=1.0, depth=4, location=(0, 1.3, 1.0), rotation=(0, math.pi / 2, 0))
    bk = bpy.context.object; assign(bk, mat("backdrop", (0.012, 0.013, 0.014), rough=0.9)); smooth(bk, 0)
    F = lambda *a, **k: finish(*a, **k)
    if model == "moonstone":   top = ldc(m, 0.226, 0.055, F("moonstone", (0.80, 0.82, 0.86), rough=0.16, coat=0.6, aniso=0.2), m.wire_n, "MOONSTONE", "TK-MS 17", dome=True, trim=m.chrome)
    elif model == "carnelian": top = ldc(m, 0.226, 0.055, F("carnelian", (0.55, 0.13, 0.05), rough=0.28), m.wire_g, "CARNELIAN", "TK-CA 17", dome=True, trim=m.brass)
    elif model == "jade":      top = ldc(m, 0.226, 0.055, F("jade", (0.10, 0.28, 0.20), rough=0.3), m.wire_n, "JADE", "TK-JD 17", dome=True)
    elif model == "hematite":  top = ldc(m, 0.187, 0.047, F("hematite", (0.24, 0.24, 0.26), rough=0.2), m.wire_k, "HEMATITE", "TK-HM 23", dome=False)
    elif model == "onyx":      top = ldc(m, 0.187, 0.047, m.lacquer, m.wire_n, "ONYX", "TK-OX 23", dome=False, trim=m.chrome)
    elif model == "citrine":   top = ldc(m, 0.110, 0.055, F("citrine", (0.80, 0.62, 0.22), rough=0.3), m.wire_n, "CITRINE", "TK-CI 73", dome=False, short=True)
    elif model == "topaz":     top = sdc(m, 0.122, 0.025, F("topaz", (0.62, 0.40, 0.16), rough=0.28), "TOPAZ", three_heads=True)
    elif model == "beryl":     top = sdc(m, 0.122, 0.025, F("beryl", (0.42, 0.66, 0.68), rough=0.3), "BERYL", three_heads=True)
    elif model == "zircon":    top = sdc(m, 0.120, 0.018, F("zircon", (0.55, 0.56, 0.58), rough=0.22), "ZIRCON")
    elif model == "slate":     top = flat_dynamic(m, 0.172, 0.0385, 0.025, F("slate", (0.18, 0.19, 0.2), rough=0.6, metal=0.3, aniso=0.0), "SLATE")
    else:                      top = reference(m)
    # light: a soft key high left, a cool rim behind, a little warm fill
    def area(name, loc, rot, size, power, col, sy=None):
        l = bpy.data.lights.new(name, 'AREA'); l.shape = 'RECTANGLE'; l.size = size; l.energy = power; l.color = col
        if sy: l.size_y = sy
        o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc; o.rotation_euler = rot
    area("key", (-0.55, -0.55, 0.6), (math.radians(50), 0, math.radians(-45)), 0.6, 18, (1.0, 0.95, 0.88))
    area("rim", (0.45, 0.45, 0.4), (math.radians(65), 0, math.radians(135)), 0.15, 10, (0.8, 0.9, 1.0), sy=0.9)
    area("rim2", (-0.45, 0.45, 0.35), (math.radians(65), 0, math.radians(-135)), 0.15, 5, (0.8, 0.9, 1.0), sy=0.9)
    area("fill", (0.4, -0.7, 0.15), (math.radians(80), 0, math.radians(30)), 0.8, 2.5, (1.0, 0.86, 0.72))
    w = bpy.data.worlds.new("w"); sc.world = w
    w.use_nodes = True; w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.003, 0.0035, 0.004, 1)
    cd = bpy.data.cameras.new("cam"); cd.lens = 85; cd.dof.use_dof = True; cd.dof.aperture_fstop = 5.6
    cam = bpy.data.objects.new("cam", cd); sc.collection.objects.link(cam); sc.camera = cam
    h = top                                                      # frame the whole microphone and its stand
    dist = max(0.6, h * 3.05)
    cam.location = (0.0, -dist, h * 0.53); cam.rotation_euler = (math.radians(90), 0, 0)
    cd.dof.focus_distance = dist
    sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.samples = samples
    sc.cycles.use_adaptive_sampling = True; sc.cycles.adaptive_threshold = 0.02; sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = res; sc.render.resolution_percentage = 100
    try: sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'
    except Exception: pass
    sc.render.image_settings.file_format = 'JPEG'; sc.render.image_settings.quality = 92
    sc.render.filepath = out
    bpy.ops.render.render(write_still=True)

if __name__ == "__main__":
    import argparse
    a = argparse.ArgumentParser(); a.add_argument("model"); a.add_argument("--s", type=int, default=64); a.add_argument("--w", type=int, default=520); a.add_argument("--h", type=int, default=720)
    a.add_argument("--out")
    args = a.parse_args()
    build(args.model, args.out or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "resources", "mics", "portraits", f"{args.model}.jpg"), (args.w, args.h), args.s)

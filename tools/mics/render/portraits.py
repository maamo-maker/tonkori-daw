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

def slim_ribbon(m, L, D, body_m, name):
    """Build 68. A slim end-fire ribbon (published length and width): a glassy body, a long domed wire head open on both
    faces for the figure-8, on a clip."""
    r = D / 2
    z = mics.stand(0, 0, 0, 0.1, m, r=0.007)
    bpy.ops.mesh.primitive_torus_add(major_radius=r + 0.003, minor_radius=0.0022, location=(0, 0, z + 0.02))
    smooth(assign(bpy.context.object, m.black), 0)
    body_h = L * 0.48
    cyl(r, body_h, z, body_m, bevel=0.0008)
    plate_on_cylinder(r, z + body_h * 0.55, min(0.014, D * 0.9), 0.0055, m.nickel, m.ink, name)
    head = z + body_h
    ring_knurl(r + 0.0006, 0.004, head, m.nickel, teeth=120)
    head_h = L - body_h - r * 0.8 - 0.004
    cyl(r * 0.9, head_h, head + 0.004, m.silk)
    grille_shell(r + 0.0004, head_h, head + 0.004, r * 0.8, m.wire_n, around=96, pitch=0.0011)
    for side in (-1, 1):                                                  # the ribbon's two open faces
        bpy.ops.mesh.primitive_cube_add(size=1, location=(0, side * (r * 0.92), head + 0.004 + head_h * 0.5))
        w = bpy.context.object; w.scale = (r * 0.62, 0.0008, head_h * 0.86); assign(w, m.black)
    return head + 0.004 + head_h + r * 0.8

def slim_dynamic(m, L, D, body_m, name):
    """Build 68. A hand-held dynamic (published length and widest diameter): a tapered handle, a ribbed waist and a
    domed wire head, on a clip."""
    r = D / 2
    z = mics.stand(0, 0, 0, 0.1, m, r=0.007)
    bpy.ops.mesh.primitive_torus_add(major_radius=r * 0.7 + 0.003, minor_radius=0.0022, location=(0, 0, z + 0.03))
    smooth(assign(bpy.context.object, m.black), 0)
    handle = L * 0.62
    bpy.ops.mesh.primitive_cone_add(vertices=128, radius1=r * 0.62, radius2=r * 0.82, depth=handle, location=(0, 0, z + handle / 2))
    smooth(assign(bpy.context.object, body_m), 0.0008)
    text(name, 0.0042, (0, -r * 0.74, z + handle * 0.55), (math.pi / 2, 0, 0), m.ink_lt, spacing=1.3)
    w = z + handle
    for k in range(5):                                                    # the ribbed waist
        cyl(r * 0.86, 0.0018, w + k * 0.0032, m.nickel if k % 2 == 0 else m.black, bevel=0.0003)
    head = w + 0.016
    head_h = L - handle - 0.016 - r * 0.75
    cyl(r * 0.94, head_h, head, m.silk)
    grille_shell(r, head_h, head, r * 0.75, m.wire_n, around=110, pitch=0.0012)
    return head + head_h + r * 0.75

def round_pressure(m, D, body_m, name):
    """Build 68. A non-directional pressure microphone (published head diameter): a round enamelled housing with a
    perforated chrome front and a chrome band, on a ball-and-socket joint."""
    r = D / 2
    z = mics.stand(0, 0, 0, 0.07, m)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=0.009, location=(0, 0, z + 0.006))
    smooth(assign(bpy.context.object, m.chrome), 0)
    cyl(0.0055, 0.02, z + 0.012, m.steel, bevel=0.0004)
    zc = z + 0.03 + r * 0.95
    bpy.ops.mesh.primitive_uv_sphere_add(segments=128, ring_count=64, radius=r, location=(0, 0, zc))
    h = bpy.context.object; h.scale = (1, 0.72, 1); smooth(assign(h, body_m), 0)
    bpy.ops.mesh.primitive_torus_add(major_radius=r * 0.86, minor_radius=0.0028, location=(0, -r * 0.37, zc), rotation=(math.pi / 2, 0, 0))
    smooth(assign(bpy.context.object, m.chrome), 0)
    bpy.ops.mesh.primitive_cylinder_add(vertices=128, radius=r * 0.84, depth=0.003, location=(0, -r * 0.37, zc), rotation=(math.pi / 2, 0, 0))
    smooth(assign(bpy.context.object, m.silk), 0)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=r * 0.84, location=(0, -r * 0.33, zc))
    g = bpy.context.object; g.scale = (1, 0.22, 1); assign(g, m.wire_n)
    wf = g.modifiers.new("wire", 'WIREFRAME'); wf.thickness = 0.00045
    text(name, 0.0045, (0, -r * 0.62, zc - r * 0.93), (math.pi / 2, 0, 0), m.ink_lt, spacing=1.4)
    return zc + r

def flat_condenser(m, L, W, T, body_m, name):
    """Build 68. A flat-sided large-diaphragm (published height, width and depth): a rounded slab body, its upper part a
    wire window over silk, a switch plate with two slide switches below it, on a yoke."""
    z = mics.stand(0, 0, 0, 0.03, m)
    for dx in (-(W / 2 + 0.006), W / 2 + 0.006):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(dx, 0, z + 0.05)); a = bpy.context.object
        a.scale = (0.005, 0.012, 0.1); smooth(assign(a, m.graphite), 0.0015)
        bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.008, depth=0.007, location=(dx * 1.12, 0, z + 0.07), rotation=(0, math.pi / 2, 0))
        smooth(assign(bpy.context.object, m.steel), 0.0006)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, z + 0.003)); f = bpy.context.object; f.scale = (W + 0.024, 0.012, 0.006); smooth(assign(f, m.graphite), 0.0015)
    lower = L * 0.56
    zb = z + 0.02 + lower / 2
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, zb)); b = bpy.context.object
    b.scale = (W, T, lower); smooth(assign(b, body_m), 0.008)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, -T / 2 - 0.0003, zb + lower * 0.22)); sp = bpy.context.object
    sp.scale = (W * 0.6, 0.001, 0.022); smooth(assign(sp, m.black), 0.0008)
    for dx in (-W * 0.15, W * 0.15):                                       # two slide switches
        bpy.ops.mesh.primitive_cube_add(size=1, location=(dx, -T / 2 - 0.0012, zb + lower * 0.22)); k = bpy.context.object
        k.scale = (0.006, 0.002, 0.004); smooth(assign(k, m.nickel), 0.0006)
    text(name, 0.0058, (0, -T / 2 - 0.0005, zb - lower * 0.18), (math.pi / 2, 0, 0), m.ink_lt, spacing=1.4)
    top = z + 0.02 + lower
    upper = L - lower - 0.02
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, top + upper / 2)); g = bpy.context.object
    g.scale = (W * 0.98, T * 0.98, upper); smooth(assign(g, m.silk), 0.008)
    for k in range(22):                                                    # the wire window, both faces
        for side in (-1, 1):
            bpy.ops.mesh.primitive_cube_add(size=1, location=(0, side * (T * 0.49 + 0.0004), top + 0.004 + k * (upper - 0.008) / 21))
            l = bpy.context.object; l.scale = (W * 0.92, 0.001, 0.0011); smooth(assign(l, m.nickel), 0.0003)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, top + upper + 0.002)); c = bpy.context.object
    c.scale = (W, T, 0.004); smooth(assign(c, body_m), 0.0015)
    return top + upper + 0.004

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
    # Build 68: the classics (Amber and Basalt are the lineup's own bodies; the rest drawn to their sheets' sizes)
    elif model == "amber":     top = mics.amber(0, 0, 0, m)
    elif model == "basalt":    top = mics.basalt(0, 0, 0, m)
    elif model == "obsidian":  top = slim_ribbon(m, 0.158, 0.025, F("obsidian", (0.035, 0.035, 0.04), rough=0.38, metal=0.6, aniso=0.2), "OBSIDIAN")
    elif model == "granite":   top = slim_dynamic(m, 0.157, 0.032, F("granite", (0.30, 0.30, 0.31), rough=0.45, metal=0.5, aniso=0.1), "GRANITE")
    elif model == "galena":    top = round_pressure(m, 0.073, F("galena", (0.32, 0.29, 0.26), rough=0.38, metal=0.45, aniso=0.15), "GALENA")
    elif model == "graphite":  top = flat_condenser(m, 0.214, 0.078, 0.046, m.graphite, "GRAPHITE")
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

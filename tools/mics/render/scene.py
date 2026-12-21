import sys, math, bpy
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import *
import mics

def build(res=(1920, 1080), samples=64, out="lineup.png", only=None):
    reset()
    m = mics.M()
    sc = bpy.context.scene
    # floor and a seamless backdrop: dark slate, soft sheen
    slate = brushed("slate", (0.03, 0.031, 0.034), rough=0.42, aniso=0.0); slate.node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 0.0
    bpy.ops.mesh.primitive_plane_add(size=6, location=(0, 0.6, 0)); assign(bpy.context.object, slate)
    bpy.ops.mesh.primitive_cylinder_add(vertices=128, radius=1.2, depth=6, location=(0, 1.75, 1.2), rotation=(0, math.pi / 2, 0))
    back = bpy.context.object; assign(back, mat("backdrop", (0.02, 0.021, 0.024), rough=0.9)); smooth(back, 0)
    # the line-up: an arc, tall ones behind
    order = [("selenite", -0.36, 0.07, 0), ("garnet", -0.25, 0.02, 0), ("amber", -0.125, 0.08, 0), ("jet", 0.0, 0.14, 0),
             ("mica", 0.125, 0.08, 0), ("quartz", 0.235, 0.02, 0), ("basalt", 0.34, 0.05, -25), ("flint", 0.04, -0.36, -14)]
    for name, x, y, yaw in order:
        if only and name not in only: continue
        before = set(bpy.data.objects)
        getattr(mics, name)(0.0, 0.0, 0.0, m)
        e = bpy.data.objects.new(name, None); sc.collection.objects.link(e)
        for o in set(bpy.data.objects) - before:
            if o is not e and o.parent is None: o.parent = e
        e.location = (x, y, 0.0); e.rotation_euler = (0, 0, math.radians(yaw))
    # light: a big soft key high left, a cool strip rim behind right, a warm low fill, a top hair light
    def area(name, loc, rot, size, power, col, shape='RECTANGLE', sy=None):
        l = bpy.data.lights.new(name, 'AREA'); l.shape = shape; l.size = size; l.energy = power; l.color = col
        if sy: l.size_y = sy
        o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc; o.rotation_euler = rot
        return o
    area("key", (-0.9, -0.7, 0.9), (math.radians(55), 0, math.radians(-50)), 1.0, 38, (1.0, 0.95, 0.88))
    area("rim R", (0.85, 0.75, 0.55), (math.radians(70), 0, math.radians(130)), 0.25, 30, (0.82, 0.9, 1.0), sy=1.4)
    area("rim L", (-0.85, 0.75, 0.5), (math.radians(70), 0, math.radians(-130)), 0.25, 18, (0.82, 0.9, 1.0), sy=1.4)
    area("fill", (0.6, -1.1, 0.25), (math.radians(80), 0, math.radians(30)), 1.2, 5, (1.0, 0.86, 0.72))
    area("top", (0, 0.1, 1.3), (0, 0, 0), 0.6, 8, (1, 1, 1))
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.004, 0.0045, 0.006, 1)
    # camera: eye level with the heads, a long lens, shallow depth
    cd = bpy.data.cameras.new("cam"); cd.lens = 68; cd.dof.use_dof = True; cd.dof.aperture_fstop = 4.0
    cam = bpy.data.objects.new("cam", cd); sc.collection.objects.link(cam); sc.camera = cam
    cam.location = (0.0, -1.8, 0.215); cam.rotation_euler = (math.radians(88.6), 0, 0)
    cd.dof.focus_distance = 1.82
    sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.samples = samples
    sc.cycles.use_adaptive_sampling = True; sc.cycles.adaptive_threshold = 0.02
    sc.cycles.use_denoising = True
    try: sc.cycles.denoiser = 'OPENIMAGEDENOISE'
    except Exception: pass
    sc.cycles.max_bounces = 8; sc.cycles.glossy_bounces = 4; sc.cycles.transmission_bounces = 2
    sc.render.resolution_x, sc.render.resolution_y = res; sc.render.resolution_percentage = 100
    sc.render.film_transparent = False
    try:
        sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'
    except Exception as e: print("look", e)
    sc.render.image_settings.file_format = 'PNG'; sc.render.filepath = out
    bpy.ops.render.render(write_still=True)

if __name__ == "__main__":
    import argparse
    a = argparse.ArgumentParser(); a.add_argument("--w", type=int, default=960); a.add_argument("--h", type=int, default=540)
    a.add_argument("--s", type=int, default=16); a.add_argument("--out", default="preview.png")
    args = a.parse_args()
    build((args.w, args.h), args.s, args.out)

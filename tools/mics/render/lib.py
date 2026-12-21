# Original Tonkori microphone bodies, modelled in Blender for photoreal renders.
# None copies a real microphone's design: each is drawn to show its type (tube large-diaphragm, pencil,
# shotgun, broadcast dynamic, ribbon) with Tonkori's own proportions and details.
import bpy, bmesh, math, os
from mathutils import Vector

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
FONT = os.path.join(REPO, "resources/fonts/InstrumentSans-SemiBold.ttf")
MONO = os.path.join(REPO, "resources/fonts/GeistMono-Medium.ttf")

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)

# ---------------------------------------------------------------- materials
def mat(name, base, metal=0.0, rough=0.4, aniso=0.0, coat=0.0, emit=None, emit_str=0.0, alpha=1.0, spec=0.5):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*base, 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    try: b.inputs["Anisotropic"].default_value = aniso
    except KeyError: pass
    try: b.inputs["Coat Weight"].default_value = coat
    except KeyError: pass
    try: b.inputs["Specular IOR Level"].default_value = spec
    except KeyError: pass
    if emit is not None:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = emit_str
    if alpha < 1.0:
        b.inputs["Alpha"].default_value = alpha
    return m

def brushed(name, base, rough=0.28, aniso=0.6):
    """Metal with fine brushing: anisotropic, plus a little noise in the roughness."""
    m = mat(name, base, metal=1.0, rough=rough, aniso=aniso)
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 900; n.inputs["Detail"].default_value = 2
    mp = nt.nodes.new("ShaderNodeMapRange"); mp.inputs["To Min"].default_value = rough * 0.8; mp.inputs["To Max"].default_value = rough * 1.25
    nt.links.new(n.outputs["Fac"], mp.inputs["Value"]); nt.links.new(mp.outputs["Result"], b.inputs["Roughness"])
    return m

def fabric(name, base):
    m = mat(name, base, rough=0.95)
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 2500
    bump = nt.nodes.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = 0.4
    nt.links.new(n.outputs["Fac"], bump.inputs["Height"]); nt.links.new(bump.outputs["Normal"], b.inputs["Normal"])
    return m

def assign(o, m):
    o.data.materials.clear(); o.data.materials.append(m); return o

# ---------------------------------------------------------------- shapes
def smooth(o, bevel=0.0004, segs=3):
    if bevel > 0:
        bv = o.modifiers.new("bevel", 'BEVEL'); bv.width = bevel; bv.segments = segs; bv.limit_method = 'ANGLE'
    for p in o.data.polygons: p.use_smooth = True
    return o

def cyl(r, h, z, m, verts=128, bevel=0.0004, x=0.0, y=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h, location=(x, y, z + h / 2))
    return smooth(assign(bpy.context.object, m), bevel)

def ring_knurl(r, h, z, m, teeth=180, depth=0.00035, x=0.0, y=0.0):
    """A straight knurled ring: real teeth, not a texture."""
    me = bpy.data.meshes.new("knurl"); bm = bmesh.new()
    n = teeth * 2
    lo = [bm.verts.new((x + (r if i % 2 == 0 else r - depth) * math.cos(2 * math.pi * i / n),
                        y + (r if i % 2 == 0 else r - depth) * math.sin(2 * math.pi * i / n), z)) for i in range(n)]
    hi = [bm.verts.new((v.co.x, v.co.y, z + h)) for v in lo]
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bm.faces.new(list(reversed(lo))); bm.faces.new(hi)
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("knurl", me); bpy.context.collection.objects.link(o)
    return assign(o, m)

def grille_shell(r, h, z, dome, m, around=120, pitch=0.0013, wire=0.00028, x=0.0, y=0.0, flat_top=False):
    """A wire-mesh basket: a cylinder with a domed (or flat) top, as real woven wire."""
    rings = max(4, int(h / pitch))
    bm = bmesh.new()
    prev = None; first = None
    rows = []
    for k in range(rings + 1):
        zz = z + h * k / rings
        rows.append([bm.verts.new((x + r * math.cos(2 * math.pi * i / around), y + r * math.sin(2 * math.pi * i / around), zz)) for i in range(around)])
    if dome > 0 and not flat_top:
        drows = max(4, int((math.pi / 2 * max(r, dome)) / pitch))
        for k in range(1, drows):
            a = (math.pi / 2) * k / drows
            rr = r * math.cos(a); zz = z + h + dome * math.sin(a)
            rows.append([bm.verts.new((x + rr * math.cos(2 * math.pi * i / around), y + rr * math.sin(2 * math.pi * i / around), zz)) for i in range(around)])
    for a_, b_ in zip(rows[:-1], rows[1:]):
        for i in range(around):
            j = (i + 1) % around
            bm.faces.new((a_[i], a_[j], b_[j], b_[i]))
    me = bpy.data.meshes.new("grille"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("grille", me); bpy.context.collection.objects.link(o)
    wf = o.modifiers.new("wire", 'WIREFRAME'); wf.thickness = wire; wf.use_even_offset = True
    assign(o, m)
    return o

def disc(r, z, m, thick=0.0008, x=0.0, y=0.0, verts=96):
    return cyl(r, thick, z, m, verts=verts, bevel=0.0002, x=x, y=y)

def text(s, size, loc, rot, m, font=FONT, extrude=0.00012, spacing=1.15):
    cu = bpy.data.curves.new("t", 'FONT'); cu.body = s
    cu.font = bpy.data.fonts.load(font); cu.size = size; cu.extrude = extrude; cu.align_x = 'CENTER'; cu.align_y = 'CENTER'
    cu.space_character = spacing
    o = bpy.data.objects.new("text", cu); bpy.context.collection.objects.link(o)
    o.location = loc; o.rotation_euler = rot
    o.data.materials.append(m)
    return o

def plate_on_cylinder(r, z, w, h, m_plate, m_ink, label, x=0.0, y=0.0, sub=None):
    """A small engraved name plate, curved to the body, facing the camera (-Y)."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y - r - 0.00015, z))
    p = bpy.context.object; p.scale = (w, 0.0004, h); assign(p, m_plate); smooth(p, 0.0002)
    text(label, h * 0.42, (x, y - r - 0.0005, z + (h * 0.08 if sub else 0)), (math.pi / 2, 0, 0), m_ink)
    if sub:
        text(sub, h * 0.2, (x, y - r - 0.0005, z - h * 0.27), (math.pi / 2, 0, 0), m_ink, font=MONO, spacing=1.3)
    return p

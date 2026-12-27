"""Models and renders the artwork of a tape machine. Original work: no photographs or logos.
blender -b --factory-startup -P render.py -- output_folder [name ...]"""
import bpy, bmesh, math, sys, os
from mathutils import Vector
import numpy as np
args = sys.argv[sys.argv.index("--") + 1:]; out = os.path.abspath(args[0]); only = args[1:]
TAU = 2 * math.pi
C = bpy.context

def reset(width, height, pixels, samples=96):
    """An empty bench seen from straight above, width units wide, light from the upper left."""
    for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
    s = C.scene; s.render.engine = "CYCLES"; s.cycles.samples = samples; s.cycles.use_denoising = True; s.cycles.seed = 1
    p = C.preferences.addons["cycles"].preferences
    s.cycles.device = "CPU"
    try:                                       # ask only for NVIDIA: listing every kind of device crashes in Intel's driver on this PC
        p.compute_device_type = "OPTIX"
        found = p.get_devices_for_type("OPTIX")
        for d in found: d.use = d.type == "OPTIX"
        if found: s.cycles.device = "GPU"
    except (TypeError, AttributeError): pass
    s.render.film_transparent = True; s.render.image_settings.file_format = "PNG"; s.render.image_settings.color_mode = "RGBA"
    s.view_settings.view_transform = "Standard"; s.view_settings.look = "None"
    s.render.resolution_x = pixels; s.render.resolution_y = round(pixels * height / width); s.render.resolution_percentage = 100
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); C.collection.objects.link(cam); s.camera = cam
    cam.location = (0, 0, 20); cam.data.type = "ORTHO"; cam.data.ortho_scale = max(width, height)
    w = s.world or bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True
    b = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND"); b.inputs[0].default_value = (.75, .8, .85, 1); b.inputs[1].default_value = .55
    def area(at, size, power, colour):
        l = bpy.data.lights.new("l", "AREA"); l.size = size; l.energy = power; l.color = colour
        o = bpy.data.objects.new("l", l); C.collection.objects.link(o); o.location = at
        o.rotation_euler = (-o.location).to_track_quat("-Z", "Y").to_euler()
    area((-3.6, 4.4, 9), 3, 900, (1, .95, .87)); area((6, -3, 6), 5, 160, (.85, .92, 1))

def material(name, colour, rough=.4, metal=0., bump=0., scale=8., aniso=0., coat=0.):
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree
    b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (*colour, 1); b.inputs["Roughness"].default_value = rough; b.inputs["Metallic"].default_value = metal
    b.inputs["Coat Weight"].default_value = coat
    if aniso:
        b.inputs["Anisotropic"].default_value = aniso
        g = t.nodes.new("ShaderNodeTangent"); g.direction_type = "RADIAL"; g.axis = "Z"; t.links.new(g.outputs[0], b.inputs["Tangent"])
    if bump:                                   # hammered paint
        v = t.nodes.new("ShaderNodeTexNoise"); v.inputs["Scale"].default_value = scale; v.inputs["Detail"].default_value = 2
        c = t.nodes.new("ShaderNodeTexCoord"); t.links.new(c.outputs["Object"], v.inputs["Vector"])
        n = t.nodes.new("ShaderNodeBump"); n.inputs["Strength"].default_value = bump; n.inputs["Distance"].default_value = .05
        t.links.new(v.outputs[0], n.inputs["Height"]); t.links.new(n.outputs[0], b.inputs["Normal"])
    return m

def flat(name, rings, z, thick, bevel, mat):
    """A flat plate: the first ring is its outline and the others are holes."""
    c = bpy.data.curves.new(name, "CURVE"); c.dimensions = "2D"; c.fill_mode = "BOTH"; c.extrude = thick / 2 - bevel; c.bevel_depth = bevel; c.bevel_resolution = 3; c.offset = -bevel
    for r in rings:
        s = c.splines.new("POLY"); s.points.add(len(r) - 1); s.use_cyclic_u = True
        for p, (x, y) in zip(s.points, r): p.co = (x, y, 0, 1)
    o = bpy.data.objects.new(name, c); C.collection.objects.link(o); o.location.z = z; c.materials.append(mat); return o

def lathe(name, profile, mat, at=(0, 0, 0), n=192, flutes=0):
    """profile: (radius, height, depth of fluting) from the outside bottom to the middle top."""
    v = []; f = []
    for r, z, d in profile:
        for i in range(n):
            a = TAU * i / n; q = r - d * (.5 - .5 * math.cos(flutes * a)); v.append((q * math.cos(a), q * math.sin(a), z))
    for k in range(len(profile) - 1):
        for i in range(n): j = (i + 1) % n; f.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
    f.append(tuple(range((len(profile) - 1) * n, len(profile) * n)))
    m = bpy.data.meshes.new(name); m.from_pydata(v, [], f); m.update(); m.materials.append(mat)
    o = bpy.data.objects.new(name, m); C.collection.objects.link(o); o.location = at
    for p in m.polygons: p.use_smooth = True
    e = o.modifiers.new("e", "EDGE_SPLIT"); e.split_angle = math.radians(35); return o

def pin(r, h, mat, at, round=.12): return lathe("pin", [(r, 0, 0), (r, h - r * round, 0), (r * (1 - round * .3), h - r * round * .3, 0), (r * (1 - round), h, 0)], mat, at)

def block(size, at, mat, bevel=.08):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at); o = C.object; o.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    b = o.modifiers.new("b", "BEVEL"); b.width = bevel; b.segments = 5; o.data.materials.append(mat)
    for p in o.data.polygons: p.use_smooth = True
    o.modifiers.new("n", "WEIGHTED_NORMAL"); return o

def floor():
    bpy.ops.mesh.primitive_plane_add(size=60); C.object.is_shadow_catcher = True

def shoot(name, whole=False):
    path = os.path.join(out, name + ".png"); C.scene.render.filepath = path; bpy.ops.render.render(write_still=True)
    if whole: return
    # Fade the outermost shadow, so that a picture never ends in a straight edge.
    im = bpy.data.images.load(path); w, h = im.size; px = np.empty(w * h * 4, np.float32); im.pixels.foreach_get(px); px = px.reshape(h, w, 4)
    m = .045 * w; x = np.minimum(np.arange(w), np.arange(w)[::-1]); y = np.minimum(np.arange(h), np.arange(h)[::-1])
    px[..., 3] *= np.clip(x / m, 0, 1)[None, :] * np.clip(y / m, 0, 1)[:, None]
    if name.startswith("knob"):                         # round things need a round edge to their shadow
        half = 2.45 / 2; gx = (np.arange(w) + .5) / w * 2 * half - half; gy = (np.arange(h) + .5) / h * 2 * half - half
        px[..., 3] *= np.clip((1.2 - np.hypot(gx[None, :], gy[:, None])) / .18, 0, 1) ** 1.5
    im.pixels.foreach_set(px.ravel()); im.update(); im.save(); bpy.data.images.remove(im)

circle = lambda r, n=256: [(r * math.cos(TAU * i / n), r * math.sin(TAU * i / n)) for i in range(n)]
def opening(k, inner=.37, outer=.87, spoke=.075, corner=.055):
    """One of the six openings of a spool: a sector with rounded corners, k turns of 60 degrees round."""
    pts = []
    def arc(cx, cy, a0, a1, m=10): pts.extend((cx + corner * math.cos(a0 + (a1 - a0) * i / m), cy + corner * math.sin(a0 + (a1 - a0) * i / m)) for i in range(m + 1))
    h = math.radians(30)                       # half the sector, whose middle lies along x
    def centre(r):                             # touching both the spoke's edge and the circle of radius r
        d = spoke + corner; a = h - math.asin(d / r); return r * math.cos(a), r * math.sin(a), a
    ix, iy, ia = centre(inner + corner); ox, oy, oa = centre(outer - corner)
    arc(ix, -iy, math.pi - ia, 1.5 * math.pi - h); arc(ox, -oy, -math.pi / 2 - h, -oa)
    pts.extend((outer * math.cos(oa * t / 12), outer * math.sin(oa * t / 12)) for t in range(-11, 12))
    arc(ox, oy, oa, math.pi / 2 + h); arc(ix, iy, math.pi / 2 + h, math.pi + ia)
    pts.extend((inner * math.cos(ia * t / 12), inner * math.sin(ia * t / 12)) for t in range(11, -12, -1))
    a = k * TAU / 6 + h; return [(x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)) for x, y in pts]

def spool(step, steps):
    reset(2.5, 2.5, 360); floor()
    alu = material("alu", (.74, .75, .75), .33, 1, aniso=.6); dark = material("hub", (.03, .03, .032), .35, coat=.4); steel = material("steel", (.8, .8, .8), .2, 1)
    rings = [circle(.98)] + [opening(k) for k in range(6)]
    turning = [flat("low", rings, .05, .03, .008, alu), flat("top", rings, .22, .03, .008, alu)]
    lathe("core", [(.33, .05, 0), (.33, .21, 0), (.1, .21, 0)], alu)
    for k in range(6):
        a = TAU * k / 6; turning.append(pin(.022, .02, steel, (.27 * math.cos(a), .27 * math.sin(a), .235)))
        turning.append(pin(.016, .012, steel, (.93 * math.cos(a), .93 * math.sin(a), .235)))
    for o in turning: o.rotation_mode = "XYZ"
    e = bpy.data.objects.new("e", None); C.collection.objects.link(e)
    for o in turning: o.parent = e
    lathe("cap", [(.2, .22, .012), (.2, .36, .012), (.185, .38, .01), (.15, .385, 0), (.14, .37, 0)], dark, flutes=36); pin(.045, .1, steel, (0, 0, .36), .3)
    e.rotation_euler.z = -math.radians(60) * step / steps            # clockwise, as the app turns it

def knob(step, steps):
    """The knob under a light that stays where it is. It has 24 flutes, so it is alike every 15 degrees: steps cover only that.
    The app draws the white pointer, which would spoil the symmetry."""
    reset(2.45, 2.45, 240); floor(); m = material("bakelite", (.018, .017, .016), .28, coat=.5)
    e = bpy.data.objects.new("e", None); C.collection.objects.link(e)
    for o in (lathe("knob", [(1, 0, 0), (1, .1, 0), (.96, .15, 0), (.82, .185, 0), (.8, .19, .08), (.76, .75, .08), (.7, .82, .05), (.62, .84, 0), (.55, .8, 0)], m, n=384, flutes=24),
              lathe("top", [(.54, .78, 0), (.54, .81, 0), (.52, .82, 0)], material("disc", (.75, .76, .76), .3, 1, aniso=.7))): o.parent = e
    e.rotation_euler.z = -TAU / 24 * step / steps                     # clockwise

def lampshade(style="enamel"):
    """The app's icon: our own model of a green enamelled lampshade like the one the Workshop struck.
    For the manual's cover also as bare polygons (facets), and a mask of which of those to show (which): see cover.py."""
    poly = style != "enamel"
    reset(2, 2, 1024, 256); s = C.scene
    for o in list(bpy.data.objects):
        if o.type == "LIGHT": bpy.data.objects.remove(o, do_unlink=True)
    b = next(n for n in s.world.node_tree.nodes if n.type == "BACKGROUND"); b.inputs[0].default_value = (.8, .9, 1, 1); b.inputs[1].default_value = .16
    def soft(at, to, sx, sy, power):
        l = bpy.data.lights.new("l", "AREA"); l.shape = "ELLIPSE"; l.size = sx; l.size_y = sy; l.energy = power
        o = bpy.data.objects.new("l", l); C.collection.objects.link(o); o.location = at; o.rotation_euler = (Vector(to) - o.location).to_track_quat("-Z", "Y").to_euler()
    soft((-.4, 1.2, 4), (-.4, 1.2, 0), 13, 11, 900); soft((-6.5, -3, 2.4), (0, 0, .5), 1.8, 1.8, 170); soft((5, -3, .8), (0, 0, .4), .8, 2.5, 30)
    # Enamel, with a few chips down to the steel.
    green = material("enamel", (.038, .085, .014), .13, coat=.6); white = material("inside", (.8, .75, .62), .3, coat=.3); n = green.node_tree; e = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED")
    g = n.nodes.new("ShaderNodeNewGeometry"); noise = n.nodes.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 9; noise.inputs["Detail"].default_value = 4; n.links.new(g.outputs["Position"], noise.inputs["Vector"]); last = None
    for x, y, z, r in ((-.30, -.82, .27, .085), (.52, -.50, .43, .075), (-.66, -.36, .40, .05), (.30, -.93, .10, .04)):
        d = n.nodes.new("ShaderNodeVectorMath"); d.operation = "DISTANCE"; d.inputs[1].default_value = (x, y, z); n.links.new(g.outputs["Position"], d.inputs[0])
        a = n.nodes.new("ShaderNodeMath"); a.operation = "MULTIPLY_ADD"; a.inputs[1].default_value = .14; n.links.new(noise.outputs[0], a.inputs[0]); n.links.new(d.outputs["Value"], a.inputs[2])
        m = n.nodes.new("ShaderNodeMath"); m.operation = "LESS_THAN"; m.inputs[1].default_value = r + .07; n.links.new(a.outputs[0], m.inputs[0])
        if last is not None: k = n.nodes.new("ShaderNodeMath"); k.operation = "MAXIMUM"; n.links.new(last.outputs[0], k.inputs[0]); n.links.new(m.outputs[0], k.inputs[1]); last = k
        else: last = m
    def between(socket, a, b):
        x = n.nodes.new("ShaderNodeMapRange"); x.inputs["To Min"].default_value = a; x.inputs["To Max"].default_value = b; n.links.new(last.outputs[0], x.inputs["Value"]); n.links.new(x.outputs[0], e.inputs[socket])
    c = n.nodes.new("ShaderNodeMix"); c.data_type = "RGBA"; c.inputs[6].default_value = (.038, .085, .014, 1); c.inputs[7].default_value = (.075, .05, .042, 1); n.links.new(last.outputs[0], c.inputs[0]); n.links.new(c.outputs[2], e.inputs["Base Color"])
    between("Roughness", .13, .7); between("Coat Weight", .6, 0)
    def turned(name, corners, rounds):
        """A sheet of steel spun to a profile, smoothed through its corners."""
        p = [Vector(c) for c in corners]
        for _ in range(0 if poly else rounds): p = [p[0]] + [q for a, b in zip(p, p[1:]) for q in (a.lerp(b, .25), a.lerp(b, .75))] + [p[-1]]
        k = 36 if poly else 256
        v = [(r * math.cos(TAU * i / k), r * math.sin(TAU * i / k), z) for r, z in p for i in range(k)]
        f = [(j * k + i, j * k + (i + 1) % k, (j + 1) * k + (i + 1) % k, (j + 1) * k + i) for j in range(len(p) - 1) for i in range(k)]
        m = bpy.data.meshes.new(name); m.from_pydata(v, [], f); m.update(); m.materials.append(green); m.materials.append(white); o = bpy.data.objects.new(name, m); C.collection.objects.link(o)
        for q in m.polygons: q.use_smooth = not poly
        s = o.modifiers.new("thick", "SOLIDIFY"); s.thickness = .022; s.offset = -1; s.material_offset = 1; s.material_offset_rim = 0; return o
    turned("shade", [(1.045, .0), (1.06, .035), (1.03, .065), (.985, .05), (.965, .10), (.92, .27), (.78, .43), (.58, .52), (.455, .555), (.435, .60), (.425, .68), (.33, .725), (.25, .74)], 3)
    neck = turned("neck", [(.285, .725), (.268, .75), (.27, .95), (.262, 1.10), (.20, 1.40), (.188, 1.445), (.165, 1.45), (.115, 1.45)], 3)
    # One arched cut right through, for the two openings.
    pts = [(-.125, 1.35), (.125, 1.35), (.15, 1.22), (.19, 1.0), (.205, .88), (.185, .78), (.12, .715), (0, .69), (-.12, .715), (-.185, .78), (-.205, .88), (-.19, 1.0), (-.15, 1.22)]
    for _ in range(3): pts = [q for a, b in zip(pts, pts[1:] + pts[:1]) for q in ((a[0] * .75 + b[0] * .25, a[1] * .75 + b[1] * .25), (a[0] * .25 + b[0] * .75, a[1] * .25 + b[1] * .75))]
    m = bpy.data.meshes.new("cut"); q = len(pts); m.from_pydata([(x, y, z) for y in (-1, 1) for x, z in pts], [], [tuple(range(q)), tuple(range(2 * q - 1, q - 1, -1))] + [(i, i + q, (i + 1) % q + q, (i + 1) % q) for i in range(q)]); m.update()
    cut = bpy.data.objects.new("cut", m); C.collection.objects.link(cut); cut.rotation_euler.z = math.radians(-14); cut.hide_render = True
    bm = bmesh.new(); bm.from_mesh(m); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(m); bm.free()
    b = neck.modifiers.new("cut", "BOOLEAN"); b.object = cut; b.operation = "DIFFERENCE"; b.solver = "EXACT"
    v = neck.modifiers.new("edge", "BEVEL"); v.width = .005; v.segments = 2; v.limit_method = "ANGLE"
    if poly:
        def glow(name, colour):
            m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; b = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED"); b.inputs["Base Color"].default_value = (0, 0, 0, 1); b.inputs["Roughness"].default_value = 1
            b.inputs["Specular IOR Level"].default_value = 0; b.inputs["Emission Color"].default_value = (*colour, 1); b.inputs["Emission Strength"].default_value = 1; return m
        import random; chance = random.Random(1963)
        for o in [o for o in bpy.data.objects if o.name in ("shade", "neck")]:
            bpy.context.view_layer.objects.active = o
            for x in [x for x in o.modifiers if x.type == "BEVEL"]: o.modifiers.remove(x)
            for x in list(o.modifiers): bpy.ops.object.modifier_apply(modifier=x.name)
            if style == "which":
                o.data.materials.clear(); o.data.materials.append(glow("hide", (0, 0, 0))); o.data.materials.append(glow("show", (1, 1, 1)))
                for q in o.data.polygons: q.material_index = 1 if q.center.x + .10 * q.center.z > .02 + chance.uniform(-.13, .13) else 0      # the seam frays into single polygons
            else:
                w = o.copy(); w.data = o.data.copy(); C.collection.objects.link(w); w.data.materials.clear(); w.data.materials.append(glow("line", (.95, .62, .16)))
                x = w.modifiers.new("lines", "WIREFRAME"); x.thickness = .009; x.use_even_offset = False
                o.data.materials.clear(); o.data.materials.append(material("facet", (.03, .075, .03), .55))
                for q in o.data.polygons: q.material_index = 0
    cam = s.camera; cam.data.type = "PERSP"; cam.data.lens = 85; a = math.radians(30); at = Vector((0, 0, .60)); cam.location = at + Vector((0, -math.cos(a), math.sin(a))) * 5.6; cam.rotation_euler = (at - cam.location).to_track_quat("-Z", "Y").to_euler()

def splash(step, steps):
    """The loading window's picture: a tape deck at work, after the one drawn at the top of our web page. The left spool, with twice the tape, turns half as fast."""
    reset(12, 4.8, 1520, 160); s = C.scene; t = step / steps; cam = s.camera; cam.data.type = "PERSP"; cam.data.lens = 70; at = Vector((0, .12, 0)); a = math.radians(33)
    cam.location = at + Vector((0, -math.sin(a), math.cos(a))) * 23.6; cam.rotation_euler = (at - cam.location).to_track_quat("-Z", "Y").to_euler()
    for l in [o for o in bpy.data.objects if o.type == "LIGHT"]: l.data.energy *= 1.25; l.location *= 1.5
    def soft(at, to, sx, sy, power, colour=(1, 1, 1)):
        l = bpy.data.lights.new("l", "AREA"); l.shape = "RECTANGLE"; l.size = sx; l.size_y = sy; l.energy = power; l.color = colour
        o = bpy.data.objects.new("l", l); C.collection.objects.link(o); o.location = at; o.rotation_euler = (Vector(to) - o.location).to_track_quat("-Z", "Y").to_euler()
    soft((0, 9, 7), (0, 0, 0), 14, 2.5, 420, (1, .97, .92))
    floor(); C.object.location.z = -.55
    alu = material("alu", (.76, .77, .77), .3, 1, aniso=.6); steel = material("steel", (.8, .8, .8), .18, 1); dark = material("hub", (.03, .03, .032), .35, coat=.4); rubber = material("rubber", (.03, .028, .026), .7); plain = material("can", (.62, .63, .63), .36, 1)
    paint = material("paint", (.15, .235, .25), .5, .1, bump=.22, scale=16); lower = material("lower", (.055, .085, .09), .5, bump=.3, scale=18); brown = material("tape", (.105, .045, .024), .34, .1, coat=.3)
    def rounded(x0, y0, x1, y1, r, m=14): return [(cx + r * math.cos(b + TAU / 4 * i / m), cy + r * math.sin(b + TAU / 4 * i / m)) for cx, cy, b in ((x1 - r, y1 - r, 0), (x0 + r, y1 - r, TAU / 4), (x0 + r, y0 + r, TAU / 2), (x1 - r, y0 + r, TAU * .75)) for i in range(m + 1)]
    flat("deck", [rounded(-5.62, -4.6, 5.62, 2.5, .34)], -.27, .54, .07, paint); flat("trim", [rounded(-5.44, -4.4, 5.44, 2.32, .24), rounded(-5.40, -4.36, 5.40, 2.28, .22)], .004, .012, .003, plain)
    for x in (-5.12, 5.12): pin(.1, .05, steel, (x, 2.0, 0), .3); o = block((.15, .022, .02), (x, 2.0, .05), dark, .003); o.rotation_euler.z = .5 + x
    size = 1.72; packs = {-3.3: 1.42, 3.3: .71}; low, high = .1, .34
    for x, wound in packs.items():
        flat("well", [circle(1.9), circle(1.84)], .008, .02, .006, plain); C.scene.objects["well" if x < 0 else "well.001"].location = (x, .55, .008)
        rings = [circle(.98 * size)] + [[(size * u, size * v) for u, v in opening(k)] for k in range(6)]; e = bpy.data.objects.new("e", None); C.collection.objects.link(e); e.location = (x, .55, 0)
        turning = [flat("low", rings, .07, .04, .01, alu), flat("top", rings, .38, .04, .01, alu)]
        for k in range(6): b = TAU * k / 6; turning.append(pin(.04, .035, steel, (.27 * size * math.cos(b), .27 * size * math.sin(b), .4)))
        turning.append(lathe("cap", [(.34, .38, .02), (.34, .6, .02), (.315, .64, .016), (.26, .65, 0), (.24, .62, 0)], dark, flutes=36)); turning.append(pin(.08, .1, steel, (0, 0, .62), .3))
        for o in turning: o.parent = e
        e.rotation_euler.z = math.radians(60 if x < 0 else 120) * t                # anticlockwise: the tape leaves by the left and comes back by the right
        m = material("wound", (.12, .055, .03), .36, .15, aniso=.75); n = m.node_tree; w = n.nodes.new("ShaderNodeTexWave"); w.wave_type = "RINGS"; w.rings_direction = "Z"; w.inputs["Scale"].default_value = 5; w.inputs["Distortion"].default_value = .5; w.inputs["Detail"].default_value = 3
        c = n.nodes.new("ShaderNodeTexCoord"); r = n.nodes.new("ShaderNodeMix"); r.data_type = "RGBA"; r.inputs[6].default_value = (.10, .043, .024, 1); r.inputs[7].default_value = (.165, .08, .042, 1); n.links.new(c.outputs["Object"], w.inputs["Vector"]); n.links.new(w.outputs[1], r.inputs[0]); n.links.new(r.outputs[2], next(q for q in n.nodes if q.type == "BSDF_PRINCIPLED").inputs["Base Color"])
        lathe("pack", [(wound, low, 0), (wound, high, 0), (.5, high, 0)], m, (x, .55, 0))
    # The tape, on its edge: off the left spool, round a roller, past the heads, round another and on to the right spool.
    ry, rr, rx, line = -1.72, .17, 5.0, -1.72 - .17; path = []
    def tangent(x, r):                         # the straight that touches a spool's tape and its roller, both on the outside
        side = -1 if x < 0 else 1; p, q = Vector((x, .55)), Vector((side * rx, ry)); d = q - p; far = d.length; d /= far; k = (r - rr) / far; h = math.sqrt(1 - k * k)
        n = min((Vector((d.x * k - d.y * h * j, d.y * k + d.x * h * j)) for j in (-1, 1)), key=lambda v: -side * v.x); return p + n * r, q + n * rr, math.atan2(n.y, n.x)
    a0, a1, na = tangent(-3.3, 1.42); b0, b1, nb = tangent(3.3, .71); na %= TAU; path = [a0, a1] + [Vector((-rx + rr * math.cos(v), ry + rr * math.sin(v))) for v in np.linspace(na, 1.5 * math.pi, 14)[1:]]
    path += [Vector((rx + rr * math.cos(v), ry + rr * math.sin(v))) for v in np.linspace(-math.pi / 2, nb, 14)] + [b0]
    v = [(p.x, p.y, z) for p in path for z in (low + .02, high - .02)]; m = bpy.data.meshes.new("ribbon"); m.from_pydata(v, [], [(2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1) for i in range(len(path) - 1)]); m.materials.append(brown)
    o = bpy.data.objects.new("ribbon", m); C.collection.objects.link(o); x = o.modifiers.new("thick", "SOLIDIFY"); x.thickness = .025; x.offset = 0
    for x in (-rx, rx): lathe("roller", [(.24, 0, 0), (.24, .07, 0), (rr, .08, 0), (rr, .37, 0), (.24, .38, 0), (.24, .43, 0), (.21, .45, 0), (.07, .45, 0)], steel, (x, ry, 0)); pin(.06, .1, dark, (x, ry, .42), .3)
    # The heads, the capstan and its rubber wheel.
    flat("headplate", [rounded(-2.3, -2.62, 2.3, -.82, .16)], .03, .06, .02, lower)
    for x in (-1.35, -.45, .45): block((.72, .62, .46), (x, line + .50, .27), plain, .07); lathe("face", [(.22, .05, 0), (.22, .48, 0), (.2, .5, 0)], steel, (x, line + .235, 0))
    pin(.075, .6, steel, (1.5, line + .09, 0)); pin(.3, .42, rubber, (1.5, line - .315, .03)); pin(.1, .5, steel, (1.5, line - .315, .03)); block((.2, .62, .08), (1.5, line - .55, .5), plain, .03)
    # A meter at work, and the light that says so.
    case = material("case", (.022, .02, .019), .3, coat=.5); my = 1.2
    def shift(o, x, y): o.location.x += x; o.location.y += y; return o
    shift(flat("back", [rounded(-1.02, -.74, 1.02, .74, .1)], .06, .12, .03, case), 0, my); shift(flat("front", [rounded(-1.02, -.74, 1.02, .74, .1), rounded(-.9, -.42, .9, .62, .05)], .2, .2, .035, case), 0, my)
    face = material("face", (.8, .72, .53), .6); b = next(n for n in face.node_tree.nodes if n.type == "BSDF_PRINCIPLED"); b.inputs["Emission Color"].default_value = (1, .78, .45, 1); b.inputs["Emission Strength"].default_value = .35
    block((1.85, 1.1, .02), (0, my + .1, .13), face, .004); red = material("red", (.55, .02, .012), .5); foot = my - .36
    for i in range(11):
        v = math.radians(48 - 9.6 * i); r = .86; o = block((.018 if i % 2 else .026, .07 if i % 2 else .12, .006), (-r * math.sin(v), foot + r * math.cos(v), .143), red if i > 7 else case, .001); o.rotation_euler.z = v
    v = math.radians(8 - 15 * math.sin(TAU * t) - 9 * math.sin(2 * TAU * t + 1)); o = block((.016, .84, .008), (-.42 * math.sin(v), foot + .42 * math.cos(v), .17), case, .001); o.rotation_euler.z = v
    block((1.7, .22, .05), (0, foot - .12, .2), case, .02)
    lathe("bezel", [(.17, 0, 0), (.17, .08, 0), (.14, .11, 0), (.12, .08, 0)], steel, (0, .12, 0)); lamp = material("lamp", (.8, .03, .015), .2, coat=.6); b = next(n for n in lamp.node_tree.nodes if n.type == "BSDF_PRINCIPLED"); b.inputs["Emission Color"].default_value = (1, .06, .02, 1); b.inputs["Emission Strength"].default_value = 2.2
    lathe("lamp", [(.12, .06, 0), (.115, .11, 0), (.09, .15, 0), (.05, .17, 0), (.01, .178, 0)], lamp, (0, .12, 0))
    for i in range(4): block((.4, .27, .2), (-.75 + .5 * i, -.42, .08), material("key", ((.75, .7, .58), (.75, .7, .58), (.1, .1, .1), (.5, .05, .03))[i], .32, coat=.3), .05)

def make(name):
    if name == "icon": lampshade()
    elif name == "facets": lampshade("facets")
    elif name == "which": lampshade("which")
    elif name.startswith("spool"): spool(int(name[5:]), 20)
    elif name.startswith("splash"): splash(int(name[6:]), 36)
    elif name == "pack":
        reset(2, 2, 288); m = material("tape", (.12, .055, .03), .38, .15, aniso=.75); t = m.node_tree
        w = t.nodes.new("ShaderNodeTexWave"); w.wave_type = "RINGS"; w.rings_direction = "Z"; w.inputs["Scale"].default_value = 7; w.inputs["Distortion"].default_value = .6; w.inputs["Detail"].default_value = 3
        c = t.nodes.new("ShaderNodeTexCoord"); r = t.nodes.new("ShaderNodeMix"); r.data_type = "RGBA"; r.inputs[6].default_value = (.10, .045, .025, 1); r.inputs[7].default_value = (.17, .085, .045, 1)
        t.links.new(c.outputs["Object"], w.inputs["Vector"]); t.links.new(w.outputs[1], r.inputs[0]); b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED"); t.links.new(r.outputs[2], b.inputs["Base Color"])
        lathe("pack", [(.99, 0, 0), (.99, .13, 0), (.98, .14, 0), (.05, .14, 0)], m)
    elif name.startswith("knob"): knob(int(name[4:]), 10)
    elif name.startswith("key_"):
        reset(1.9, 1.35, 190); floor(); low = name == "key_down"; colour = (.42, .42, .42)              # grey: the app colours it
        block((1.62, 1.06, .1), (0, 0, .02), material("well", (.02, .02, .02), .6), .05)
        block((1.5, .94, .4), (0, 0, .02 if low else .12), material("cap", colour, .32, coat=.3), .1)
    elif name == "heads":
        reset(7, 2.4, 700); floor(); steel = material("steel", (.78, .78, .78), .22, 1); alu = material("alu", (.6, .61, .61), .38, 1); rubber = material("rubber", (.03, .028, .026), .7); dark = material("base", (.07, .08, .08), .45, bump=.5, scale=14)
        block((6.4, 1.7, .16), (0, 0, .08), dark, .07)
        for x in (-2.95, 2.95):
            for y in (-.62, .62): pin(.075, .2, steel, (x, y, 0))
        for x in (-1.35, -.2, .95):                                  # erase, record, replay: screened cans with a rounded face
            block((.86, .78, .5), (x, -.3, .3), alu, .07); lathe("face", [(.27, 0, 0), (.27, .5, 0), (.25, .53, 0)], steel, (x, .06, 0))
        for x in (-2.35, 2.62): pin(.2, .55, steel, (x, .22, .1)); pin(.27, .06, steel, (x, .22, .6))
        pin(.1, .75, steel, (1.95, .52, .1)); pin(.36, .5, rubber, (1.95, .02, .1)); pin(.12, .56, steel, (1.95, .02, .1))
    elif name == "fader":                                           # ribbed for the finger. Grey: the app colours it, and draws the black line across its middle
        reset(3, 2.6, 180); floor(); m = material("grip", (.42, .42, .42), .35, coat=.3); block((2.5, 2.1, .4), (0, 0, .25), m, .16)
        for i, (y, z) in enumerate(((-.84, .50), (-.62, .44), (-.42, .39), (.42, .39), (.62, .44), (.84, .50))): block((2.3, .15, .30), (0, y, z), m, .07)
    elif name == "jack":
        reset(2.6, 2.6, 78); floor(); lathe("ring", [(1, 0, 0), (1, .16, 0), (.93, .22, 0), (.62, .22, 0), (.55, .16, 0), (.55, .02, 0)], material("nickel", (.78, .77, .74), .25, 1, aniso=.5))
        lathe("hole", [(.56, .02, 0), (.56, .03, 0), (.5, .03, 0)], material("hole", (.004, .004, .004), .9))
    elif name == "plate":
        reset(3, 4, 900); bpy.ops.mesh.primitive_plane_add(size=9)
        C.object.data.materials.append(material("paint", (.34, .355, .34), .42, .25, bump=.05, scale=60))
    elif name == "meter":                                           # the app draws the scale and the needle
        reset(3.2, 2.3, 640); floor(); case = material("case", (.022, .02, .019), .3, coat=.5)
        def rounded(x0, y0, x1, y1, r, m=10):
            return [(cx + r * math.cos(a + TAU / 4 * i / m), cy + r * math.sin(a + TAU / 4 * i / m)) for cx, cy, a in ((x1 - r, y1 - r, 0), (x0 + r, y1 - r, TAU / 4), (x0 + r, y0 + r, TAU / 2), (x1 - r, y0 + r, TAU * .75)) for i in range(m + 1)]
        flat("back", [rounded(-1.46, -1.02, 1.46, 1.02, .14)], .1, .2, .04, case)
        flat("front", [rounded(-1.42, -.98, 1.42, .98, .12), rounded(-1.27, -.5, 1.27, .84, .07)], .36, .36, .05, case)
        face = material("face", (.8, .72, .53), .6); b = next(n for n in face.node_tree.nodes if n.type == "BSDF_PRINCIPLED"); b.inputs["Emission Color"].default_value = (1, .78, .45, 1); b.inputs["Emission Strength"].default_value = .16      # a lamp behind it
        block((2.7, 1.5, .02), (0, .17, .21), face, .005)
        for y in (-.62, -.88): block((2.5, .025, .03), (0, y, .54), case, .01)
        pin(.1, .06, material("brass", (.72, .53, .25), .28, 1, aniso=.5), (0, -.75, .53), .3); o = block((.17, .025, .02), (0, -.75, .592), material("slot", (.02, .02, .02), .8), .003); o.rotation_euler.z = .5
    elif name == "arm":                                             # the loop stand, after the one in the museum. It turns about the middle of the picture, its drum half a radian clockwise from straight down
        reset(17, 17, 1088); floor(); a = .5; L = 5.8; brown = material("brown", (.030, .010, .006), .55, 0, bump=.10, scale=5); hub = material("hub", (.085, .028, .014), .42, 0, coat=.15); steel = material("steel", (.75, .75, .74), .28, 1, aniso=.5)
        dx, dy = -math.sin(a), -math.cos(a); x, y = L * dx, L * dy; turn = math.atan2(dy, dx)
        round_ = lambda cx, cy, start: [(cx + 1.06 * math.cos(start + math.pi * i / 48), cy + 1.06 * math.sin(start + math.pi * i / 48)) for i in range(49)]
        flat("arm", [round_(0, 0, turn + TAU / 4) + round_(x, y, turn - TAU / 4)], .55, .3, .06, brown)
        lathe("disc", [(2.14, .72, 0), (2.2, .78, 0), (2.2, .86, 0), (2.12, .93, 0), (1.0, .96, 0), (.9, .96, 0)], brown, (x, y, 0))
        lathe("hub", [(.86, .9, 0), (.86, 1.45, 0), (.97, 1.55, 0), (.97, 1.72, 0), (.88, 1.86, 0), (.7, 1.93, 0), (.3, 1.94, 0), (.26, 1.9, 0)], hub, (x, y, 0)); pin(.22, .12, steel, (x, y, 1.88), .3); o = block((.34, .06, .03), (x, y, 2.0), material("slot", (.02, .02, .02), .8), .005); o.rotation_euler.z = .9
    elif name == "screw":
        reset(2.4, 2.4, 72); floor(); steel = material("steel", (.75, .75, .74), .28, 1, aniso=.5); pin(1, .3, steel, (0, 0, 0), .3); o = block((1.7, .2, .1), (0, 0, .29), material("slot", (.02, .02, .02), .8), .01); o.rotation_euler.z = .6
    shoot(name, name in ("plate", "pack", "icon", "facets", "which") or name.startswith("splash"))

names = ["pack", "key_up", "key_down", "fader", "jack", "heads", "plate", "screw", "arm", "meter", "icon", "facets", "which"] + ["spool%02d" % i for i in range(20)] + ["knob%d" % i for i in range(10)] + ["splash%02d" % i for i in range(36)]
for n in names:
    if not only or n in only: make(n)

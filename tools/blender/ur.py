"""Rebuild the Ur set with Blender 5, using millimetres in the construction code."""

import random
import sys
from itertools import pairwise
from math import atan2, cos, pi, sin, sqrt
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Quaternion, Vector

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "assets/models"
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.length_unit = "MILLIMETERS"
rng = random.Random(1928)
noise = np.random.default_rng(378)
tau = 2 * pi


# Periodic value noise in material space. Colour textures travel with each GLB.
def field(n, nx, ny):
    a = noise.standard_normal((ny, nx)).astype("f")

    def expand(data, cells):
        u = np.arange(n) * cells / n
        i = np.floor(u).astype(int)
        t = (u - i).astype("f")
        t = (t * t * (3 - 2 * t))[:, None]
        return data[i] * (1 - t) + data[(i + 1) % cells] * t

    return expand(expand(a, ny).T, nx).T


def material(name, hexcode, rough, kind="stone", n=512):
    mat = bpy.data.materials.new(name)
    if not mat.use_nodes:
        mat.use_nodes = True
    nodes = mat.node_tree.nodes
    bsdf = nodes.get("Principled BSDF")
    bsdf.inputs["Roughness"].default_value = rough
    rgb = np.array(list(bytes.fromhex(hexcode))) / 255
    rgb = ((rgb + 0.055) / 1.055) ** 2.4
    mat.diffuse_color = (*rgb, 1)
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    if kind == "plain":
        return mat
    y, x = np.mgrid[:n, :n] / n
    broad = field(n, 5, 6)
    grain = field(n, 72, 80)
    dust = field(n, n, n)
    cloud = sum(field(n, i, i) * (8 / i) ** 0.5 for i in (8, 16, 32, 64, 128, 256))
    tint = np.zeros((n, n, 3), "f")
    if kind == "wood":
        wave = np.sin(tau * (y * 57 + 0.7 * field(n, 4, 7) + 0.11 * field(n, 12, 14)))
        variation = (
            0.27 * field(n, 6, 150)
            + 0.18 * field(n, 15, n)
            + 0.09 * wave
            + 0.11 * broad
            + 0.065 * dust
        )
    elif kind == "shell":
        wave = np.sin(tau * (y * 16 + x * 4 + 0.4 * broad + 0.08 * cloud))
        variation = 0.08 * cloud + 0.045 * wave + 0.045 * grain + 0.04 * dust
        tint += field(n, 7, 10)[:, :, None] * [0.009, 0.016, 0.04]
    else:
        vein = np.exp(-abs(broad + 0.36 * cloud + 0.09 * grain) * 16)
        variation = 0.18 * cloud + 0.12 * grain + 0.13 * dust + 0.16 * broad
        tint += vein[:, :, None] * [0.041, 0.038, 0.032]
        if name == "Lapis":
            tint += ((grain + 0.3 * dust > 2.35)[:, :, None]) * [0.58, 0.33, 0.12]
    pixels = np.ones((n, n, 4), "f")
    pixels[:, :, :3] = np.clip(
        rgb * np.maximum(0.23, 1 + variation[:, :, None]) + tint, 0, 1
    )
    tex = nodes.new("ShaderNodeTexImage")
    tex.location = (-600, 300)
    img = bpy.data.images.new(name, width=n, height=n, alpha=False)
    # Byte images expect display-encoded RGB in Blender.
    pixels[:, :, :3] = np.clip(1.055 * pixels[:, :, :3] ** (1 / 2.4) - 0.055, 0, 1)
    img.pixels.foreach_set(pixels.ravel())
    img.update()
    img.pack()
    tex.image = img
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    return mat


shell = material("River shell", "e9d6b1", 0.32, "shell", 1024)
lapis = material("Lapis", "142e63", 0.27, "stone", 1024)
red = material("Red limestone", "a63420", 0.41)
ink = material("Filled incisions", "261918", 0.64, "plain")
wood = material("Oiled timber", "69371f", 0.48, "wood", 1024)
shale = material("Dark stone", "36353b", 0.38)
tip = material("Pale tips", "fff1cc", 0.28, "shell")
back = material("Bitumen", "271c1a", 0.62, "plain")


class Part:
    def __init__(self):
        self.v, self.f, self.m = [], [], []

    def face(self, vertices, mat):
        self.f.append(vertices)
        self.m.append(mat)

    def prism(self, poly, z, top, mat):
        # Counterclockwise polygon seen from above.
        n = len(poly)
        offset = len(self.v)
        for h in (z, top):
            self.v.extend((x, y, h) for x, y in poly)
        self.face(list(reversed(range(offset, offset + n))), mat)
        self.face(list(range(offset + n, offset + 2 * n)), mat)
        for i in range(n):
            a, b = offset + i, offset + (i + 1) % n
            self.face([a, b, b + n, a + n], mat)

    def box(self, x, y, w, d, z, h, mat):
        a, b = w / 2, d / 2
        self.prism(
            [(x - a, y - b), (x + a, y - b), (x + a, y + b), (x - a, y + b)],
            z,
            z + h,
            mat,
        )

    def finish(self, name, bevel=0):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.v, [], self.f)
        slots = list(dict.fromkeys(self.m))
        for mat in slots:
            mesh.materials.append(mat)
        for f, m in zip(mesh.polygons, self.m):
            f.material_index = slots.index(m)
        if bevel:
            bm = bmesh.new()
            bm.from_mesh(mesh)
            bm.normal_update()
            bmesh.ops.bevel(
                bm,
                geom=list(bm.edges),
                offset=bevel,
                segments=3,
                affect="EDGES",
                clamp_overlap=True,
                material=-1,
            )
            if tip in slots:
                # Assign each bevel according to the same cutting planes as the tips.
                for face in bm.faces:
                    center = face.calc_center_median()
                    marked = any(
                        center.dot(p) > 0.68 * p.length_squared for p in corners[:2]
                    )
                    face.material_index = slots.index(tip if marked else shale)
            bm.to_mesh(mesh)
            bm.free()
        mesh.update()
        # Box-project each facet in a consistent grain direction per material.
        uv = mesh.uv_layers.new(name="Grain")
        size = {
            wood: (220, 65),
            shell: (58, 58),
            lapis: (37, 37),
            red: (33, 33),
            shale: (16, 16),
            tip: (12, 12),
        }
        coords = np.empty((len(mesh.loops), 2), "f")
        for f in mesh.polygons:
            axis = max(range(3), key=lambda i: abs(f.normal[i]))
            i, j = [(1, 2), (0, 2), (0, 1)][axis]
            w, h = size.get(slots[f.material_index], (50, 50))
            for k in f.loop_indices:
                p = mesh.vertices[mesh.loops[k].vertex_index].co
                coords[k] = (p[i] / w + 0.43, p[j] / h + 0.37)
        uv.data.foreach_set("uv", coords.ravel())
        for v in mesh.vertices:
            v.co *= 0.001
        mesh.update()
        ob = bpy.data.objects.new(name, mesh)
        scene.collection.objects.link(ob)
        return ob


# The wide end, bridge and short end occupy the three intervals below.
X = [-128.75, -93.25, -57.75, -22.25, 17.75, 53.25, 93.25, 128.75]
Y = [34, 0, -34]
outline = [
    (-150.5, -55),
    (-0.5, -55),
    (-0.5, -28.5),
    (71.5, -28.5),
    (71.5, -55),
    (150.5, -55),
    (150.5, 55),
    (71.5, 55),
    (71.5, 28.5),
    (-0.5, 28.5),
    (-0.5, 55),
    (-150.5, 55),
]
# Allow 0.35 mm for the side mosaic within the measured case dimensions.
outline = [
    (x + (0.35 if x in (-150.5, 71.5) else -0.35), y + (0.35 if y < 0 else -0.35))
    for x, y in outline
]
base = Part()
base.prism(outline, 0, 20.9, wood)
base.prism(outline, 20.9, 23, back)
base.finish("01 | Wooden case and bedding", 0.48)
rails, panels, filet, marquetry = Part(), Part(), Part(), Part()

# The frieze runs around all twelve edges, including both returns at the neck.
for (x, y), (xx, yy) in zip(outline, outline[1:] + outline[:1]):
    length = abs(xx - x) + abs(yy - y)
    dx, dy = (xx - x) / length, (yy - y) / length

    def edge(part, u, v, w, h, z, depth, mat, x=x, y=y, dx=dx, dy=dy):
        part.box(
            x + u * dx - v * dy,
            y + u * dy + v * dx,
            w if dx else h,
            h if dx else w,
            z,
            depth,
            mat,
        )

    for z in (2.4, 17.9):
        edge(rails, length / 2, 0.5, length - 0.8, 1.32, z, 1.12, shell)
    edge(rails, length / 2, 0.55, length - 0.7, 1.48, 4, 13.3, back)
    count = max(2, round(length / 10))
    step = (length - 0.9) / count
    # Draw a repeating chevron ribbon in local (distance, height) coordinates.
    for i in range(count):
        lo, hi = 0.45 + i * step, 0.45 + (i + 1) * step
        mid = (lo + hi) / 2
        start = len(marquetry.v)
        marquetry.prism(
            [(lo + 0.13, 4.28), (hi - 0.13, 4.28), (mid, 10.37)],
            0,
            0.35,
            lapis if i % 2 else red,
        )
        marquetry.prism(
            [(lo + 0.13, 17.02), (mid, 10.93), (hi - 0.13, 17.02)],
            0,
            0.35,
            red if i % 2 else lapis,
        )
        marquetry.prism(
            [(lo + 0.12, 4.84), (mid - 0.2, 10.65), (lo + 0.12, 16.46)], 0, 0.35, shell
        )
        marquetry.prism(
            [(hi - 0.12, 4.84), (hi - 0.12, 16.46), (mid + 0.2, 10.65)], 0, 0.35, shell
        )
        for k in range(start, len(marquetry.v)):
            u, h, t = marquetry.v[k]
            marquetry.v[k] = (x + u * dx + t * dy, y + u * dy - t * dx, h)
    edge(filet, length / 2, 1.32, length - 2.3, 1.05, 22.65, 0.98, shell)

# Lapis grid, outer shell pinstripes and the two decorated rails of the bridge.
for left, right, cols in ((-150.5, -0.5, range(4)), (71.5, 150.5, range(6, 8))):
    for y in (-51, -17, 17, 51):
        for col in cols:
            rails.box(X[col], y, 35.32, 3.52, 22.63, 1.17, lapis)
    for row in Y:
        for i in range(len(cols) + 1):
            rails.box(left + 4 + i * 35.5, row, 3.48, 30.3, 22.63, 1.17, lapis)
for x in (-2.25, 73.25):
    rails.box(x, 0, 0.96, 30.35, 22.66, 1.12, shell)
    for sign in (-1, 1):
        rails.box(x, 17 * sign, 4.46, 3.5, 22.63, 1.17, lapis)
for x in (0.0, 35.5, 71.0):
    rails.box(x, 0, 3.36, 30.35, 22.66, 1.14, lapis)
for sign in (-1, 1):
    for x in X[4:6]:
        rails.box(x, 17 * sign, 35.34, 3.5, 22.63, 1.17, lapis)
    for i in range(11):
        x = 2 + 6.7 * i
        rails.box(x, 22.7 * sign, 6.43, 7.2, 22.67, 1.04, shell)
        marquetry.prism(
            [
                (x - 2.94, 22.7 * sign),
                (x, 22.7 * sign - 3.31),
                (x + 2.94, 22.7 * sign),
                (x, 22.7 * sign + 3.31),
            ],
            23.68,
            23.77,
            red if i % 2 else lapis,
        )
rails.finish("02 | Lapis lattice and case binding", 0.15)
filet.finish("03 | Shell stringing", 0.1)
marquetry.finish("04 | Chevron mosaic", 0.045)

# Thin inlaid shapes sit just proud of the plaques. Make broad rings as bands
# so the shell inside them is the same continuous piece of material.
art = Part()


def point(x, y):
    return (cx + x * cr - y * sr, cy + y * cr + x * sr)


def ellipse(x, y, a, b=None, angle=0, n=32):
    b = b if b is not None else a
    r, s = cos(angle), sin(angle)
    return [
        (x + r * a * cos(t) - s * b * sin(t), y + s * a * cos(t) + r * b * sin(t))
        for t in (tau * i / n for i in range(n))
    ]


def fill(shape, mat, layer=0):
    art.prism([point(*p) for p in shape], 23.87, 23.928 + layer * 0.010, mat)


def line(shape, width, layer=1, mat=ink, loop=True):
    # A joined ribbon with a mitre at each corner.
    pts = [Vector(point(*p)) for p in shape]
    start = len(art.v)
    for i, p in enumerate(pts):
        a = (p - pts[i - 1]).normalized()
        b = (pts[(i + 1) % len(pts)] - p).normalized()
        if not loop and i == 0:
            a = b
        if not loop and i == len(pts) - 1:
            b = a
        d = (a + b) * (width * 0.5 / max(0.32, 1 + a.dot(b)))
        v = Vector((-d.y, d.x))
        for q in (p - v, p + v):
            art.v.append((*q, 23.928 + layer * 0.010))
    for i in range(len(pts) if loop else len(pts) - 1):
        a, b = start + 2 * i, start + 2 * ((i + 1) % len(pts))
        art.face([a, b, b + 1, a + 1], mat)


def dot(x, y, r, mat, layer=1):
    fill(ellipse(x, y, r, n=24 if r > 1 else 12), mat, layer)


def roundel(x, y, r):
    for radius, width in ((1, 0.34), (0.82, 0.2)):
        line(ellipse(x, y, r * radius), width)
    dot(x, y, 0.57 * r, ink)
    dot(x, y, 0.505 * r, lapis, 2)


def flower():
    for i in range(8):
        t = tau * i / 8
        c, s = cos(t), sin(t)

        def radial(u, v, c=c, s=s):
            return (c * u - s * v, s * u + c * v)

        petal = [radial(2.12, 0), radial(9.8, -3.19)]
        petal += [
            radial(9.8 + 3.15 * cos(a), 3.19 * sin(a))
            for a in (-pi / 2 + pi * j / 12 for j in range(1, 13))
        ]
        fill(petal, red if i % 2 == 0 else lapis)
        line(petal, 0.37, 1)
        line([radial(3.2, 0), radial(9.5, 0)], 0.24, 1, shell, False)
        dot(*radial(10.5, 0), 0.64, shell, 2)
        dot(*radial(10.5, 0), 0.3, ink, 3)
        a = t + pi / 8
        dot(13 * cos(a), 13 * sin(a), 0.54, ink)
    for r, mat, k in [
        (3.44, ink, 2),
        (3.05, shell, 3),
        (2.58, ink, 4),
        (2.29, red, 5),
        (0.86, ink, 6),
        (0.56, shell, 7),
    ]:
        dot(0, 0, r, mat, k)
    for x in (-12, 12):
        for y in (-12, 12):
            roundel(x, y, 1.73)


def eyes():
    for x in (-7.25, 7.25):
        for y in (-7.25, 7.25):
            # The four incised eyelids face the corners of the plaque.
            a = atan2(y, x)

            def local(u, v, x=x, y=y, a=a):
                return (x + u * cos(a) - v * sin(a), y + u * sin(a) + v * cos(a))

            for scale in (1, 0.89):
                lid = [
                    local(
                        8.55 * scale * cos(t),
                        5.82 * scale * sin(t) * (0.7 + 0.3 * abs(sin(t))),
                    )
                    for t in (i * tau / 32 for i in range(32))
                ]
                line(lid, 0.3 if scale == 1 else 0.21)
            roundel(x, y, 4.36)
            for u in (-6.1, 6.1):
                dot(*local(u, 0), 0.56, ink)
    line(ellipse(0, 0, 1.8, n=16), 0.3)
    dot(0, 0, 1, red)


def five(x, y, r):
    for a, b in [(-1, -1), (-1, 1), (0, 0), (1, -1), (1, 1)]:
        roundel(x + a * r * 2.15, y + b * r * 2.15, r)


def bordered(x, y, r):
    for i in range(4):
        c, s = cos(i * pi / 2), sin(i * pi / 2)

        def side(u, v, c=c, s=s):
            return (x + r * (c * u - s * v), y + r * (s * u + c * v))

        line([side(-1, 1), side(1, 1)], 0.31, 2, ink, False)
        line([side(-0.71, 0.71), side(0.71, 0.71)], 0.27, 2, ink, False)
        for j in range(6):
            a, b = -1 + j / 3, -1 + (j + 1) / 3
            fill(
                [side(a, 0.988), side((a + b) * 0.355, 0.734), side(b, 0.988)],
                ink if j % 2 else red,
                0,
            )
    five(x, y, r * 0.194)


motifs = ["REFE  RB", "QFQRFQEF", "REFE  RB"]
for row, y in enumerate(Y):
    for col, x in enumerate(X):
        code = motifs[row][col]
        if code == " ":
            continue
        cx, cy = x + rng.uniform(-0.07, 0.07), y + rng.uniform(-0.07, 0.07)
        theta = rng.uniform(-0.006, 0.006)
        cr, sr = cos(theta), sin(theta)
        panels.prism(
            [
                point(u, v)
                for u, v in (
                    (-15.75, -14.97),
                    (15.75, -14.97),
                    (15.75, 14.97),
                    (-15.75, 14.97),
                )
            ],
            22.65,
            23.9,
            shell,
        )
        if code == "R":
            flower()
        if code == "E":
            eyes()
        if code == "F":
            five(0, 0, 4.23)
        if code == "B":
            bordered(0, 0, 13.78)
        if code == "Q":
            for u in (-7.14, 7.14):
                for v in (-7.14, 7.14):
                    bordered(u, v, 6.78)
panels.finish("05 | Twenty shell plaques", 0.21)
art.finish("06 | Stone inlays and engraving")


def export(objects, name):
    bpy.ops.object.select_all(action="DESELECT")
    for ob in objects:
        ob.select_set(True)
    bpy.ops.export_scene.gltf(
        filepath=str(OUT / (name + ".glb")),
        use_selection=True,
        export_format="GLB",
        export_animations=False,
        export_yup=True,
    )


board = list(scene.objects)
export(board, "Board")

# Regular tetrahedron, face down, centroid at the pivot. Truncate all tips
# equally. Two of the corners have shell inserts, cut into the same solid.
edge = 19.0
height = sqrt(2 / 3) * edge
corners = [Vector((0, 0, 0.75 * height))] + [
    Vector((edge / sqrt(3) * cos(a), edge / sqrt(3) * sin(a), -0.25 * height))
    for a in (pi / 2, pi / 2 + tau / 3, pi / 2 + 2 * tau / 3)
]
die = Part()
indices = {}


def vertex(i, j, t):
    key = i, j, t
    if key not in indices:
        indices[key] = len(die.v)
        die.v.append(corners[i].lerp(corners[j], t))
    return indices[key]


def facet(verts, mat):
    a, b, c = (die.v[v] for v in verts[:3])
    if (b - a).cross(c - a).dot(a) < 0:
        verts.reverse()
    die.face(verts, mat)


for i in range(4):
    others = [j for j in range(4) if j != i]
    cuts = [0.064, 0.24] if i < 2 else [0.064]
    facet([vertex(i, j, cuts[0]) for j in others], tip if i < 2 else shale)
    for j, k in zip(others, others[1:] + others[:1]):
        for a, b in pairwise(cuts):
            facet(
                [vertex(i, j, a), vertex(i, k, a), vertex(i, k, b), vertex(i, j, b)],
                tip,
            )
    face = []
    for j, k in zip(others, others[1:] + others[:1]):
        face.extend(
            [
                vertex(j, k, 0.24 if j < 2 else 0.064),
                vertex(k, j, 0.24 if k < 2 else 0.064),
            ]
        )
    facet(face, shale)
stone = die.finish("Throwing stone | Two shell points", 0.46)
export([stone], "Die")

# A four-die studio arrangement. Two upturned shell points score a two.
for i, (x, y, angle) in enumerate(
    [(-50, -80, 0.64), (-19, -87, -0.15), (12, -77, 1.38), (47, -84, 0.1)]
):
    ob = stone if i == 0 else stone.copy()
    if i:
        scene.collection.objects.link(ob)
    ob.location = (x * 0.001, y * 0.001, 0.00025 * height)
    ob.rotation_mode = "QUATERNION"
    ob.rotation_quaternion = Quaternion((0, 0, 1), angle) @ corners[
        (0, 2, 0, 3)[i]
    ].rotation_difference(Vector((0, 0, 1)))

# Studio props and lighting are excluded from the game exports.
table = Part()
table.box(0, 0, 1400, 1200, -40, 40, material("Table", "382319", 0.63, "wood", 1024))
table.finish("Studio | Table")


def aim(obj, target):
    obj.rotation_euler = (
        (Vector(target) - obj.location).to_track_quat("-Z", "Y").to_euler()
    )


def area(label, location, size, power, colour):
    light = bpy.data.lights.new(label, "AREA")
    light.shape = "DISK"
    light.energy = power
    light.size = size
    light.color = colour
    obj = bpy.data.objects.new(label, light)
    scene.collection.objects.link(obj)
    obj.location = location
    aim(obj, (0, 0, 0))


area("Window", (-0.235, -0.185, 0.34), 0.26, 3.65, (1, 0.87, 0.71))
area("Skylight", (0.31, 0.12, 0.36), 0.32, 2.45, (0.73, 0.83, 1))
area("Rim", (-0.27, 0.38, 0.11), 0.26, 0.9, (1, 0.78, 0.54))
scene.world = bpy.data.worlds.new("Gallery")
scene.world.color = (0.11, 0.11, 0.14)
bpy.ops.object.camera_add(location=(0.118, -0.49, 0.572))
cam = bpy.context.object
scene.camera = cam
cam.data.lens = 68
cam.data.clip_start = 0.001
aim(cam, (0, -0.009, 0.013))
scene.render.engine = "CYCLES"
scene.cycles.samples = 24
scene.cycles.use_denoising = True
scene.render.resolution_x = 2000
scene.render.resolution_y = 1200
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "PNG"
scene.render.filepath = str(ROOT / "docs/ur-set.png")
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"
bpy.context.preferences.filepaths.save_version = 0
(ROOT / "build").mkdir(exist_ok=True)
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT / "build/Ur.blend"))
if "--render-set" in sys.argv:
    bpy.ops.render.render(write_still=True)
    # A low detail shot for checking the tip cuts and side mosaic.
    cam.location = (0.045, -0.219, 0.068)
    cam.data.lens = 63
    aim(cam, (0.023, -0.076, 0.01))
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 800
    scene.render.filepath = str(ROOT / "docs/ur-dice.png")
    bpy.ops.render.render(write_still=True)

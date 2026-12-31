"""Build the setting GLBs in Blender. Coordinates are millimetres, Z up, +Y away."""

import random
from math import cos, exp, pi, sin, tau
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

OUT = Path(__file__).resolve().parents[2] / "assets/models"
bpy.ops.wm.read_factory_settings(use_empty=True)


class Model:
    """One static mesh per prop, with material subsets for the Quick 3D renderer."""

    def __init__(self):
        self.vertices = []
        self.faces = []
        self.attributes = []

    def points(self, coords):
        start = len(self.vertices)
        self.vertices.extend(coords)
        return list(range(start, len(self.vertices)))

    def face(self, indices, material, smooth=False, uv=None):
        self.faces.append(indices)
        self.attributes.append((material, smooth, uv))

    def bridge(self, a, b, material, smooth=True):
        for i in range(len(a)):
            self.face([a[i - 1], a[i], b[i], b[i - 1]], material, smooth)

    def export(self, name):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata([Vector(v) * 0.001 for v in self.vertices], [], self.faces)
        slots = list(dict.fromkeys(attr[0] for attr in self.attributes))
        for key in slots:
            mesh.materials.append(bpy.data.materials.get(key) or bpy.data.materials.new(key))
        layer = mesh.uv_layers.new()
        for face, (material, smooth, uv) in zip(mesh.polygons, self.attributes, strict=True):
            face.use_smooth = smooth
            face.material_index = slots.index(material)
            # Project small parts onto their two broadest axes.
            normal_axis = max(range(3), key=lambda k: abs(face.normal[k]))
            axes = [i for i in range(3) if i != normal_axis]
            for i, loop in enumerate(face.loop_indices):
                p = self.vertices[mesh.loops[loop].vertex_index]
                layer.data[loop].uv = uv[i] if uv else (p[axes[0]] / 64, p[axes[1]] / 64)
        mesh.update()
        ob = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(ob)
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.ops.export_scene.gltf(
            filepath=str(OUT / (name + ".glb")),
            use_selection=True,
            export_format="GLB",
            export_animations=False,
            export_yup=True,
        )

    def beam(self, center, size, material, bevel=1.5, angle=0, taper=0):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        for v in bm.verts:
            v.co = Vector([p * length for p, length in zip(v.co, size)])
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=3, affect="EDGES")
        bm.verts.index_update()
        rotation = Matrix.Rotation(angle, 3, "Z")
        for v in bm.verts:
            f = 1 - taper * (0.5 - v.co.z / size[2])
            v.co.x *= f
            v.co.y *= f
        verts = self.points(rotation @ v.co + Vector(center) for v in bm.verts)
        axis = size.index(max(size))
        for face in bm.faces:
            points = [v.co for v in face.verts]
            # Grain follows the long axis of each beam, centred inside one plank band.
            uv = [(p[axis] / 440, 0.375 + (sum(p) - p[axis]) / 900) for p in points]
            self.face([verts[v.index] for v in face.verts], material, uv=uv)
        bm.free()

    def lathe(self, profile, material, n=40, origin=(0, 0, 0), axis=(0, 0, 1), deform=None, uv_height=62):
        """Follow the cross section from the underside up the outside and back inside."""
        rot = Vector((0, 0, 1)).rotation_difference(Vector(axis).normalized())
        previous = None
        for j, (radius, height) in enumerate(profile):
            ring = []
            for i in range(n):
                t = tau * i / n
                p = (radius * cos(t), radius * sin(t), height)
                if deform:
                    p = deform(*p, t)
                ring.append(rot @ Vector(p) + Vector(origin))
            current = self.points(ring)
            if previous is not None:
                mat = material(j) if callable(material) else material
                for i in range(n):
                    u = i / n
                    v = height / uv_height
                    w = profile[j - 1][1] / uv_height
                    self.face(
                        [previous[i - 1], previous[i], current[i], current[i - 1]],
                        mat,
                        True,
                        [(u, w), (u + 1 / n, w), (u + 1 / n, v), (u, v)],
                    )
            else:
                self.face(current[::-1], material(1) if callable(material) else material)
            previous = current
        self.face(current, material(j) if callable(material) else material)

    def rod(self, start, end, radius, material, n=10):
        axis = Vector(end) - Vector(start)
        self.lathe([(radius, 0), (radius, axis.length)], material, n, start, axis)


def table():
    rng = random.Random(2600)
    model = Model()
    # Neighbouring edges share a wandering saw line, then wear independently.
    # Hide the centre joint beneath the narrow bridge. Keep the outer joints
    # beyond both reserve rows so no seam follows the edge of the game board.
    edges = [-280, -162, 6, 151, 280]
    phases = [[rng.uniform(0, tau) for _ in range(4)] for _ in edges]

    def seam(edge, x):
        a, b, c, d = phases[edge]
        return (
            edges[edge]
            + 1.85 * sin(x / 85 + a)
            + 0.87 * sin(x / 34 + b)
            + 0.48 * sin(x / 13 + c)
            + 0.23 * sin(x / 5 + d)
        )

    def cut_end(ring, sign, plank):
        # Work across the sawn end, rounding the corners and varying the bevel.
        # The growth rings cross each plank at a different angle and distance from the pith.
        def cap(face):
            uv = []
            for idx in face:
                _, y, z = model.vertices[idx]
                u = (y - edges[plank]) / (edges[plank + 1] - edges[plank])
                v = 0.5 + z / 36
                uv.append(
                    (
                        0.5 + (u - 0.5) * 0.63 + 0.17 * sin(5 * plank),
                        0.49 + 0.25 * cos(3 * plank) + v * (0.17 if plank % 2 else -0.17),
                    )
                )
            model.face(face if sign < 0 else face[::-1], "End grain", uv=uv if sign < 0 else uv[::-1])

        first = Vector(model.vertices[ring[6]])
        last = Vector(model.vertices[ring[7]])
        upper, lower = [], []
        for i in range(25):
            t = i / 24
            x, y, _ = first.lerp(last, t)
            nick = 1.6 * exp(-(((t - 0.63 - 0.23 * sin(plank)) / 0.05) ** 2))
            lip = 1.9 + 0.36 * sin(y / 7) + 0.28 * cos(y / 3.1) + nick
            x += sign * (1.45 + 0.55 * sin(y / 11 + plank) - 0.33 * nick + 0.14 * cos(y / 3))
            top, bottom = model.points([(x, y, -lip), (x, y, -35 + 0.33 * cos(y / 8))])
            upper.append(top)
            lower.append(bottom)
            if i:
                cap([lower[i - 1], upper[i - 1], top, bottom])
        for face in [
            ring[:7] + [upper[0], lower[0]],
            ring[7:] + [lower[-1], upper[-1]],
            [ring[6], ring[7]] + upper[::-1],
            [ring[-1], ring[0]] + lower,
        ]:
            cap(face)

    for k in range(len(edges) - 1):
        left, right = -430 + rng.uniform(-3, 3), 430 + rng.uniform(-3, 3)
        offset = rng.random()
        chips = [(rng.uniform(left, right), rng.uniform(2, 10), rng.randrange(2)) for _ in range(15)]
        previous = None
        # The working plane stays at Z=0. Only the lips roll down into the joints.
        for i in range(217):
            x = left + (right - left) * i / 216
            section = []
            for side in (0, 1):
                edge = k + side
                sign = 1 if side == 0 else -1
                damage = sum(exp(-(((x - pos) / width) ** 2)) for pos, width, s in chips if s == side)
                gap = 0.42 + 0.18 * sin(x / 21 + edge) + 0.10 * sin(x / 4 + k) + 0.54 * damage
                lip = (2.1 if edge in (0, len(edges) - 1) else 0.68) + 0.24 * sin(x / 17 + side) + 1.25 * damage
                y = seam(edge, x) + sign * gap
                profile = [
                    (2, -36),
                    (0.55, -35.55),
                    (0, -34),
                    (0, -lip),
                    (0.22 * lip, -0.35 * lip),
                    (0.56 * lip, -0.08 * lip),
                    (lip, 0),
                ]
                for inset, h in profile if side == 0 else reversed(profile):
                    yy = y + sign * inset
                    xx = x + 1.35 * sin(yy / 23 + k) + 0.47 * sin(yy / 8)
                    section.append((xx, yy, h))
            current = model.points(section)
            if previous is not None:
                for j in range(14):
                    face = [previous[j - 1], current[j - 1], current[j], previous[j]]
                    uv = []
                    for idx in face:
                        px, py, pz = model.vertices[idx]
                        # Map each of the four modelled planks onto its own full band in the 4-plank wood atlas.
                        v = (py - edges[k]) / (edges[k + 1] - edges[k])
                        lip_wrap = (pz / 900) if v > 0.5 else (-pz / 900)
                        band_v = max(0.01, min(0.99, 0.04 + 0.92 * v + lip_wrap))
                        uv.append((px / 440 + offset, 1 - (k + band_v) / 4))
                    model.face(face, "Cedar", smooth=j not in (0, 7), uv=uv)
            if i in (0, 216):
                cut_end(current, -1 if i == 0 else 1, k)
            previous = current

    # Pegged rails and a low H-stretcher between tapered legs.
    for s in (-1, 1):
        model.beam((0, s * 201, -69), (666, 30, 66), "Frame", 2.8)
        model.beam((s * 357, 0, -69), (30, 352, 66), "Frame", 2.8)
        model.beam((s * 357, 0, -510), (33, 402, 40), "Frame", 3.2)
        for t in (-1, 1):
            x, y = s * 357, t * 201
            model.beam((x, y, -361), (61, 61, 650), "Frame", 4.4, taper=0.32)
            for h in (-59, -82):
                model.rod((x, y, h), (x, y + t * 31, h), 4.5, "End grain", 12)
            model.beam((x, y, -115), (62, 62, 12), "Frame", 2.0)
    model.beam((0, 0, -510), (748, 28, 32), "Frame", 2.5)
    model.export("Table")

    plinth = Model()
    plinth.beam((0, 0, -16), (1100, 920, 32), "Slate", 5)
    plinth.beam((0, 0, -35), (1075, 895, 6), "Bronze", 1.5)
    plinth.beam((0, 0, -365), (1050, 870, 654), "Slate", 5)
    plinth.export("Plinth")


def thrown(x, y, z, t):
    wobble = 1 + 0.012 * sin(3 * t + z / 32) + 0.007 * cos(5 * t)
    return x * wobble, y * wobble, z * (1 + 0.009 * cos(2 * t - 1))


def courtyard():
    rng = random.Random(2601)
    mat = Model()
    for i in range(46):
        x = (i - 22.5) * 4
        r = rng.uniform(1.86, 2.12)
        mat.rod(
            (x, -72 + rng.uniform(-2, 2), r),
            (x, 72 + rng.uniform(-2, 2), r),
            r,
            rng.choice(["Straw", "Reed"]),
            8,
        )
    for y in (-64, -59, -18, 18, 59, 64):
        mat.rod((-92, y, 4), (92, y, 4), 0.75, "Binding", 6)
    mat.export("Mat")

    cup = Model()
    cup.lathe(
        [
            (14, 0),
            (17, 0.8),
            (17, 3),
            (16, 4),
            (21, 19),
            (23, 31),
            (23.4, 34),
            (23.7, 36),
            (24, 41),
            (24.6, 43),
            (24.8, 45),
            (24, 46),
            (22, 46),
            (21, 44),
            (17, 19),
            (13, 6),
            (10, 5),
        ],
        lambda j: "Slip" if j in (6, 8, 10) else "Clay",
        deform=thrown,
    )
    cup.export("Cup")

    bowl = Model()
    bowl.lathe(
        [
            (14, 0),
            (18, 0),
            (19, 2),
            (19, 4),
            (30, 12),
            (36, 17),
            (38, 19),
            (40, 22),
            (41, 23),
            (42, 24),
            (42, 26),
            (41, 27),
            (39, 27),
            (38, 25),
            (33, 19),
            (22, 11),
            (15, 6),
            (11, 5),
        ],
        lambda j: "Slip" if j in (6, 8, 11) else "Clay",
        n=56,
        deform=thrown,
    )
    # Irregular fruit skins, indented ends and small pale calyxes.
    for layer, count, r, h in ((0, 4, 12, 16), (1, 7, 24, 27), (2, 3, 10, 37)):
        for i in range(count):
            a = tau * i / count + layer * 0.65
            center = Vector((r * cos(a), r * sin(a), h + rng.uniform(-1, 1)))
            direction = Vector((-sin(a), cos(a), rng.uniform(-0.25, 0.25))).normalized()
            length = rng.uniform(10, 12.5)
            width = rng.uniform(6, 7.2)
            skin = [(width * sin(pi * j / 8) ** 0.71, -length * cos(pi * j / 8)) for j in range(1, 8)]

            def wrinkle(x, y, z, t):
                ripple = 1 + 0.044 * sin(7 * t + 0.2 * z) + 0.042 * sin(4 * t - z / 9)
                return x * ripple, y * ripple, z

            bowl.lathe(skin, "Date" if i % 3 else "Amber", 18, center, direction, wrinkle)
            bowl.rod(center + direction * (length - 1.3), center + direction * length, 2, "Stalk", 7)
    bowl.export("DateBowl")


def lamplit():
    rng = random.Random(2602)
    jar = Model()
    jar.lathe(
        [
            (16, 0),
            (20, 0),
            (21, 2),
            (20, 5),
            (27, 12),
            (32, 23),
            (34, 35),
            (33, 44),
            (31, 50),
            (28, 55),
            (26, 57),
            (23, 59),
            (21, 60),
            (17, 63),
            (15, 68),
            (15, 75),
            (17, 77),
            (18, 79),
            (17, 81),
            (14, 82),
            (12, 81),
            (12, 68),
            (14, 62),
            (27, 50),
            (30, 36),
            (18, 6),
        ],
        lambda j: "Slip" if j in (8, 10, 12, 16) else "Clay",
        56,
        deform=thrown,
    )
    jar.export("Jar")

    lamp = Model()
    lamp.lathe(
        [
            (15, 0),
            (19, 0),
            (20, 2),
            (21, 4),
            (27, 8),
            (31, 13),
            (33, 17),
            (33, 19),
            (32, 20),
            (30, 20),
            (29, 18),
            (28, 15),
            (24, 10),
            (16, 5),
        ],
        "Clay",
        56,
        deform=thrown,
    )
    lamp.lathe([(26.2, 13), (26.2, 13.3)], "Oil")
    lamp.rod((17, 0, 13), (32, 0, 22), 1.8, "Wick")
    lamp.rod((31, 0, 21.5), (35, 0, 25), 1.45, "Charcoal")
    lamp.export("Lamp")

    flame = Model()
    flame.lathe(
        [(1.3, 0), (3, 2), (3.8, 5), (3.4, 8), (1.8, 13), (0.8, 17), (0.09, 21)],
        "Flame",
        16,
        uv_height=21,
        deform=lambda x, y, z, t: (x + z * z * 0.009, y * 0.65, z),
    )
    flame.export("Flame")

    # Folded linen with two woven border bands and loose warp threads.
    cloth = Model()
    previous = None
    for j in range(37):
        y = (j - 18) * 3
        row = []
        for i in range(57):
            x = (i - 28) * 3
            z = 2.9 + 1.5 * sin(x / 8 + y / 26) + 0.82 * sin(x / 4 - y / 8)
            z += 4 * exp(-(((x - 54 + y / 4) / 6) ** 2))
            # The foot of the jar presses the folds flat.
            weight = max(0, min(1, ((x - 20) ** 2 + (y + 5) ** 2 - 20**2) / 580))
            row.append((x + 2 * sin(y / 24), y + 1.4 * cos(x / 13), 3 + weight * (z - 3)))
        current = cloth.points(row)
        if j:
            for i in range(56):
                cloth.face(
                    [previous[i], previous[i + 1], current[i + 1], current[i]],
                    "Border" if i in (2, 4, 5, 50, 51, 53) else "Linen",
                    True,
                )
        for sign in (-1, 1):
            x, y0, z = row[0 if sign < 0 else -1]
            cloth.rod((x, y0, z), (x + sign * rng.uniform(4, 10), y0 + sin(j), 0.56), 0.55, "Linen", 5)
        previous = current
    cloth.export("Cloth")


def workshop():
    rng = random.Random(2603)
    shell = Model()
    # Cut blanks retain a little of the shell's original curvature.
    for x, y, angle, width, length in [
        (0, 0, 0.24, 34, 26),
        (31, -17, -0.41, 21, 23),
        (17, 23, 0.61, 19, 11),
        (-22, -23, 0.82, 16, 7),
    ]:
        previous = None
        rot = Matrix.Rotation(angle, 3, "Z")
        for i in range(11):
            u = i / 5 - 1
            h = (1 - u * u) * width * 0.085
            a, b = -length / 2 + rng.uniform(-0.35, 0.35), length / 2 + rng.uniform(-0.5, 0.5)
            profile = [(a, h + 0.4), (a + 0.6, h), (b, h), (b, h + 2.7), (b - 0.6, h + 3.1), (a, h + 3)]
            row = shell.points(rot @ Vector((u * width / 2, v, z)) + Vector((x, y, 0)) for v, z in profile)
            if i:
                shell.bridge(previous, row, "Shell", False)
            else:
                shell.face(row[::-1], "Shell")
            previous = row
        shell.face(row, "Shell")

    def chip(model, x, y, size, material, detail):
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=detail, radius=1)
        bm.verts.index_update()
        points = [Vector([v.co[i] * size[i] * rng.uniform(0.7, 1.15) for i in range(3)]) for v in bm.verts]
        base = min(p.z for p in points) + size[2] * 0.27
        ids = model.points((p.x + x, p.y + y, max(0, p.z - base)) for p in points)
        for face in bm.faces:
            model.face([ids[v.index] for v in face.verts], material)
        bm.free()

    for i in range(54):
        size = rng.uniform(0.22, 1.35)
        chip(shell, rng.gauss(4, 13), rng.gauss(-24, 5), (size, size * 0.65, size * 0.51), "Shell", 1)
    shell.export("ShellBlanks")

    lapis = Model()
    chip(lapis, 0, 0, (14, 10, 11), "Lapis", 2)
    chip(lapis, 18, 8, (7, 6, 5), "Lapis", 2)
    chip(lapis, 12, -9, (5, 3, 4), "Lapis", 1)
    lapis.export("RawLapis")

    burin = Model()
    burin.lathe(
        [(3, -66), (6, -65), (8, -61), (8, -52), (6, -29), (5.3, -18), (5, -11), (4, -9)],
        "Handle",
        16,
        (0, 0, 5.2),
        (1, 0, -0.054),
    )
    burin.lathe(
        [(5.8, -19), (5.8, -11), (3, -9), (2.7, 44), (2, 59), (0.38, 64)],
        "Copper",
        12,
        (0, 0, 5.2),
        (1, 0, -0.054),
    )
    burin.export("Burin")

    drill = Model()
    # Bow stave, binding and taut cord, with the spindle laid alongside it.
    drill.lathe(
        [(2.0 + 2.6 * sin(pi * i / 24), 7 * i - 84) for i in range(25)],
        "Handle",
        10,
        (0, 0, 4.6),
        (1, 0, 0),
        lambda x, y, z, t: (x, y + 26 * (1 - (z / 84) ** 2), z),
    )
    drill.rod((-84, 0, 4.6), (84, 0, 4.6), 0.68, "Cord", 7)
    for sign in (-1, 1):
        drill.rod((sign * 79, 3, 4.6), (sign * 84, 0, 4.6), 2.85, "Cord")
    drill.lathe(
        [(2, -57), (4, -54), (4, 28), (5.1, 32), (5.1, 39), (3, 41)], "Handle", 12, (0, -14, 5.1), (1, 0, 0)
    )
    drill.lathe([(2, 40), (1.9, 54), (0.2, 60)], "Copper", 10, (0, -14, 5.1), (1, 0, 0))
    drill.export("BowDrill")


if __name__ == "__main__":
    table()
    courtyard()
    lamplit()
    workshop()

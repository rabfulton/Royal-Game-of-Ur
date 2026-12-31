"""Pack our static Blender/procedural exports for QQuick3DGeometry using only Python's stdlib."""

import json
import math
import struct
import sys
from pathlib import Path


def _compute_tangents(positions, normals, uvs, group_indices):
    """Compute per-vertex orthogonalized tangents for crisp tangent-space normal maps."""
    n = len(positions)
    acc = [[0.0, 0.0, 0.0] for _ in range(n)]

    for indices in group_indices:
        for k in range(0, len(indices), 3):
            i0, i1, i2 = indices[k], indices[k + 1], indices[k + 2]
            p0, p1, p2 = positions[i0], positions[i1], positions[i2]
            uv0, uv1, uv2 = uvs[i0], uvs[i1], uvs[i2]

            dx1, dy1, dz1 = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
            dx2, dy2, dz2 = p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]
            du1, dv1 = uv1[0] - uv0[0], uv1[1] - uv0[1]
            du2, dv2 = uv2[0] - uv0[0], uv2[1] - uv0[1]

            det = du1 * dv2 - du2 * dv1
            if abs(det) < 1e-10:
                continue
            inv = 1.0 / det
            tx = (dv2 * dx1 - dv1 * dx2) * inv
            ty = (dv2 * dy1 - dv1 * dy2) * inv
            tz = (dv2 * dz1 - dv1 * dz2) * inv
            for idx in (i0, i1, i2):
                a = acc[idx]
                a[0] += tx
                a[1] += ty
                a[2] += tz

    tangents = []
    for i in range(n):
        nx, ny, nz = normals[i]
        tx, ty, tz = acc[i]
        # Gram-Schmidt orthogonalize T against N.
        dot = nx * tx + ny * ty + nz * tz
        tx -= nx * dot
        ty -= ny * dot
        tz -= nz * dot
        length = math.sqrt(tx * tx + ty * ty + tz * tz)
        if length > 1e-6:
            tangents.append((tx / length, ty / length, tz / length))
        else:
            # Fallback tangent perpendicular to normal.
            ux, uy, uz = (0.0, 1.0, 0.0) if abs(ny) < 0.9 else (1.0, 0.0, 0.0)
            cx = uy * nz - uz * ny
            cy = uz * nx - ux * nz
            cz = ux * ny - uy * nx
            cl = math.sqrt(cx * cx + cy * cy + cz * cz) or 1.0
            tangents.append((cx / cl, cy / cl, cz / cl))
    return tangents


def pack(path, output, materials):
    raw = path.read_bytes()
    magic, version, size, length, chunk = struct.unpack_from("<4sIII4s", raw)
    assert (magic, version, size, chunk) == (b"glTF", 2, len(raw), b"JSON")
    doc = json.loads(raw[20 : 20 + length])
    data = memoryview(raw)[28 + length :]
    assert [m["name"] for m in doc["materials"]] == materials
    assert all(set(n) <= {"mesh", "name"} for n in doc["nodes"]), (
        "Apply transforms first"
    )

    def view(index):
        item = doc["bufferViews"][index]
        assert "byteStride" not in item
        start = item.get("byteOffset", 0)
        return data[start : start + item["byteLength"]]

    def read(index, kind):
        a = doc["accessors"][index]
        assert a["type"] == kind
        fmt = {5123: "H", 5125: "I", 5126: "f"}[a["componentType"]]
        count = {"VEC3": 3, "VEC2": 2, "SCALAR": 1}[kind]
        buf = view(a["bufferView"])[a.get("byteOffset", 0) :]
        assert len(buf) == a["count"] * count * struct.calcsize(fmt)
        return struct.iter_unpack("<" + fmt * count, buf)

    for image in doc.get("images", []):
        assert image["mimeType"] == "image/png"
        (output / (image["name"].replace(" ", "") + ".png")).write_bytes(
            view(image["bufferView"])
        )

    positions = []
    normals = []
    uvs = []
    group_lists = [[] for _ in materials]
    extent = [[], [], []]
    for mesh in doc["meshes"]:
        for prim in mesh["primitives"]:
            assert prim.get("mode", 4) == 4
            attr = prim["attributes"]
            offset = len(positions)
            for pos, normal, uv in zip(
                read(attr["POSITION"], "VEC3"),
                read(attr["NORMAL"], "VEC3"),
                read(attr["TEXCOORD_0"], "VEC2"),
                strict=True,
            ):
                xyz = (pos[0] * 1000.0, pos[1] * 1000.0, pos[2] * 1000.0)
                for axis, value in zip(extent, xyz):
                    axis.append(value)
                positions.append(xyz)
                normals.append(normal)
                uvs.append((uv[0], 1.0 - uv[1]))
            grp = group_lists[prim["material"]]
            for (i,) in read(prim["indices"], "SCALAR"):
                assert i + offset < len(positions)
                grp.append(i + offset)

    tangents = _compute_tangents(positions, normals, uvs, group_lists)

    vertices = bytearray()
    for pos, normal, uv, tangent in zip(positions, normals, uvs, tangents, strict=True):
        # Compute orthonormal binormal B = N x T so tangent-space normal maps are artifact-free.
        bx = normal[1] * tangent[2] - normal[2] * tangent[1]
        by = normal[2] * tangent[0] - normal[0] * tangent[2]
        bz = normal[0] * tangent[1] - normal[1] * tangent[0]
        bl = math.sqrt(bx * bx + by * by + bz * bz) or 1.0
        binormal = (bx / bl, by / bl, bz / bl)
        vertices.extend(struct.pack("<14f", *pos, *normal, *uv, *tangent, *binormal))

    groups = [bytearray() for _ in materials]
    for g_idx, grp in enumerate(group_lists):
        groups[g_idx].extend(struct.pack(f"<{len(grp)}I", *grp))

    bounds = [fn(axis) for fn in (min, max) for axis in extent]
    counts = [len(g) // 4 for g in groups]
    assert all(n and n % 3 == 0 for n in counts)
    print(
        path.name,
        "bounds (mm)",
        [round(x, 2) for x in bounds],
        sum(counts) // 3,
        "triangles",
    )
    with (output / (path.stem + ".bin")).open("wb") as f:
        f.write(struct.pack("<6fII", *bounds, len(vertices), len(groups)))
        f.write(struct.pack(f"<{len(groups)}I", *counts))
        f.write(vertices)
        for indices in groups:
            f.write(indices)


source, dest = map(Path, sys.argv[1:])
dest.mkdir(parents=True, exist_ok=True)
# Subset order matches BoardScene.qml and MesopotamiaBackdrop.qml.
pack(
    source / "Board.glb",
    dest,
    [
        "Oiled timber",
        "Bitumen",
        "River shell",
        "Lapis",
        "Red limestone",
        "Filled incisions",
    ],
)
pack(source / "Die.glb", dest, ["Pale tips", "Dark stone"])
pack(source / "Counter.glb", dest, ["Counter body", "Counter inlay"])
pack(source / "SkyDome.glb", dest, ["Panorama"])
pack(source / "Table.glb", dest, ["End grain", "Cedar", "Frame"])
pack(source / "Plinth.glb", dest, ["Slate", "Bronze"])
pack(source / "Mat.glb", dest, ["Reed", "Straw", "Binding"])
pack(source / "Cup.glb", dest, ["Clay", "Slip"])
pack(source / "DateBowl.glb", dest, ["Clay", "Slip", "Amber", "Stalk", "Date"])
pack(source / "Jar.glb", dest, ["Clay", "Slip"])
pack(source / "Cloth.glb", dest, ["Linen", "Border"])
pack(source / "Lamp.glb", dest, ["Clay", "Oil", "Wick", "Charcoal"])
pack(source / "Flame.glb", dest, ["Flame"])
pack(source / "ShellBlanks.glb", dest, ["Shell"])
pack(source / "RawLapis.glb", dest, ["Lapis"])
pack(source / "Burin.glb", dest, ["Handle", "Copper"])
pack(source / "BowDrill.glb", dest, ["Handle", "Cord", "Copper"])

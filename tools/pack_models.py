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


def _cull_buried_triangles(stem, positions, normals, uvs, group_lists):
    """Strip triangles strictly buried inside solid Board and Table meshes."""
    if stem not in ("Board", "Table"):
        return positions, normals, uvs, group_lists

    filtered_groups = []
    for g_idx, grp in enumerate(group_lists):
        kept = []
        for k in range(0, len(grp), 3):
            i0, i1, i2 = grp[k], grp[k + 1], grp[k + 2]
            p0, p1, p2 = positions[i0], positions[i1], positions[i2]
            n0, n1, n2 = normals[i0], normals[i1], normals[i2]
            cx = (p0[0] + p1[0] + p2[0]) / 3.0
            cy = (p0[1] + p1[1] + p2[1]) / 3.0
            cz = (p0[2] + p1[2] + p2[2]) / 3.0
            nx = (n0[0] + n1[0] + n2[0]) / 3.0
            ny = (n0[1] + n1[1] + n2[1]) / 3.0
            nz = (n0[2] + n1[2] + n2[2]) / 3.0

            if stem == "Board":
                # Downward undersides buried in the board or resting flat on y=0.
                if ny < -0.5:
                    continue
                # Buried 0.12 mm vertical cylinder walls of filled incisions (subset 5).
                if g_idx == 5 and abs(ny) < 0.5:
                    continue
                # Inward-facing backs of side-wall inlay tiles (subsets 2, 3, 4).
                if g_idx in (2, 3, 4) and cy < 22.8 and abs(ny) < 0.5:
                    if (
                        (cx < -149.0 and nx > 0.5)
                        or (cx > 149.0 and nx < -0.5)
                        or (cz > 53.5 and nz < -0.5)
                        or (cz < -53.5 and nz > 0.5)
                        or (-1.0 < cx < 72.0 and cz > 27.0 and nz < -0.5)
                        or (-1.0 < cx < 72.0 and cz < -27.0 and nz > 0.5)
                        or (-2.0 < cx < 1.0 and abs(cz) > 28.0 and nx < -0.5)
                        or (70.0 < cx < 73.0 and abs(cz) > 28.0 and nx > 0.5)
                    ):
                        continue
            elif stem == "Table" and g_idx == 1:
                # Underside of tabletop planks (y=-36..-34) and buried lower plank seams;
                # camera y is clamped >= 22 mm so these can never be seen.
                if ny < -0.5:
                    continue
                if abs(ny) <= 0.5 and abs(cx) <= 433.0 and abs(cz) <= 280.0 and cy <= -10.0:
                    continue

            kept.extend((i0, i1, i2))
        filtered_groups.append(kept)

    # Compact unreferenced vertices so vertex buffers stay tight.
    remap = {}
    new_pos, new_nrm, new_uv = [], [], []
    compacted_groups = []
    for grp in filtered_groups:
        out = []
        for idx in grp:
            mapped = remap.get(idx)
            if mapped is None:
                mapped = len(new_pos)
                remap[idx] = mapped
                new_pos.append(positions[idx])
                new_nrm.append(normals[idx])
                new_uv.append(uvs[idx])
            out.append(mapped)
        compacted_groups.append(out)
    return new_pos, new_nrm, new_uv, compacted_groups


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

    positions, normals, uvs, group_lists = _cull_buried_triangles(
        path.stem, positions, normals, uvs, group_lists
    )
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


def pack_board_lite(output):
    """Build the 30-triangle BoardLite.bin matching tools/bake_board_lite.py's 2048x1024 atlas."""
    atlas_w, atlas_h = 2048.0, 1024.0
    top_x0, top_y0, top_w, top_h = 8.0, 8.0, 2032.0, 742.0
    side_row_h = 106.0
    side_rows_y = (772.0, 902.0)
    side_pad_x = 8.0
    outline_xz = [
        (-150.5, 55.0),
        (-0.5, 55.0),
        (-0.5, 28.5),
        (71.5, 28.5),
        (71.5, 55.0),
        (150.5, 55.0),
        (150.5, -55.0),
        (71.5, -55.0),
        (71.5, -28.5),
        (-0.5, -28.5),
        (-0.5, -55.0),
        (-150.5, -55.0),
    ]

    vertices = bytearray()
    indices = bytearray()
    vcount = 0

    def add_quad(pts, uvs, normal, tangent):
        nonlocal vcount
        bx = normal[1] * tangent[2] - normal[2] * tangent[1]
        by = normal[2] * tangent[0] - normal[0] * tangent[2]
        bz = normal[0] * tangent[1] - normal[1] * tangent[0]
        bl = math.sqrt(bx * bx + by * by + bz * bz) or 1.0
        binormal = (bx / bl, by / bl, bz / bl)
        base = vcount
        for pos, uv in zip(pts, uvs, strict=True):
            vertices.extend(struct.pack("<14f", *pos, *normal, *uv, *tangent, *binormal))
        vcount += 4
        indices.extend(struct.pack("<6I", base, base + 1, base + 2, base, base + 2, base + 3))

    def top_uv(x, z):
        sx = top_x0 + (x + 150.5) / 301.0 * top_w
        sy = top_y0 + (z + 55.0) / 110.0 * top_h
        return (sx / atlas_w, 1.0 - sy / atlas_h)

    # Top H-shape surface (3 quads = 6 triangles), outward normal +Y, tangent +X.
    for x0, x1, z0, z1 in (
        (-150.5, -0.5, -55.0, 55.0),
        (-0.5, 71.5, -28.5, 28.5),
        (71.5, 150.5, -55.0, 55.0),
    ):
        pts = [(x0, 24.0, z1), (x1, 24.0, z1), (x1, 24.0, z0), (x0, 24.0, z0)]
        uvs = [top_uv(x0, z1), top_uv(x1, z1), top_uv(x1, z0), top_uv(x0, z0)]
        add_quad(pts, uvs, (0.0, 1.0, 0.0), (1.0, 0.0, 0.0))

    # 12 perimeter side walls (24 triangles), matching bake_board_lite.py's two strip rows.
    edges = []
    n = len(outline_xz)
    for i in range(n):
        p0, p1 = outline_xz[i], outline_xz[(i + 1) % n]
        edges.append((p0, p1, math.hypot(p1[0] - p0[0], p1[1] - p0[1])))

    for row_idx, group in enumerate((edges[:6], edges[6:])):
        total_mm = sum(e[2] for e in group)
        avail_px = atlas_w - side_pad_x * (len(group) + 1)
        scale = avail_px / total_mm
        cur_x = side_pad_x
        py0 = side_rows_y[row_idx]
        v_top = 1.0 - py0 / atlas_h
        v_bot = 1.0 - (py0 + side_row_h) / atlas_h
        for p0, p1, length in group:
            pw = max(4.0, float(round(length * scale)))
            if cur_x + pw > atlas_w - side_pad_x:
                pw = atlas_w - side_pad_x - cur_x
            u0, u1 = cur_x / atlas_w, (cur_x + pw) / atlas_w
            tx, tz = (p1[0] - p0[0]) / length, (p1[1] - p0[1]) / length
            normal = (-tz, 0.0, tx)
            pts = [(p0[0], 0.0, p0[1]), (p1[0], 0.0, p1[1]), (p1[0], 24.0, p1[1]), (p0[0], 24.0, p0[1])]
            uvs = [(u0, v_bot), (u1, v_bot), (u1, v_top), (u0, v_top)]
            add_quad(pts, uvs, normal, (tx, 0.0, tz))
            cur_x += pw + side_pad_x

    bounds = (-150.5, 0.0, -55.0, 150.5, 24.0, 55.0)
    idx_count = len(indices) // 4
    print("BoardLite.bin bounds (mm)", list(bounds), idx_count // 3, "triangles")
    with (output / "BoardLite.bin").open("wb") as f:
        f.write(struct.pack("<6fIII", *bounds, len(vertices), 1, idx_count))
        f.write(vertices)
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
pack_board_lite(dest)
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

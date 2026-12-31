"""Generate assets/models/Counter.glb using only Python's standard library.

Produces a historically informed Ur counter disc (21.6 mm diameter, 4.8 mm tall,
resting with its base at Y = 0 in glTF Y-up metres) with a softly bevelled rim
and five inlaid quincunx dots plus a fine rim ring. Two material slots:
  0: "Counter body"  (assigned River shell or Dark stone in QML)
  1: "Counter inlay" (assigned Lapis or Pale tips in QML)
"""

import json
import math
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets/models/Counter.glb"


class MeshBuilder:
    def __init__(self):
        # Vertices as (x, y, z, nx, ny, nz, u, v) in millimetres (converted to metres on export).
        self.verts = []
        self.groups = [[], []]  # 0: body, 1: inlay

    def add_vert(self, p, n, uv):
        idx = len(self.verts)
        self.verts.append((*p, *n, *uv))
        return idx

    def add_tri(self, mat, a, b, c):
        va, vb, vc = self.verts[a], self.verts[b], self.verts[c]
        ux, uy, uz = vb[0] - va[0], vb[1] - va[1], vb[2] - va[2]
        vx, vy, vz = vc[0] - va[0], vc[1] - va[1], vc[2] - va[2]
        cx = uy * vz - uz * vy
        cy = uz * vx - ux * vz
        cz = ux * vy - uy * vx
        nx = va[3] + vb[3] + vc[3]
        ny = va[4] + vb[4] + vc[4]
        nz = va[5] + vb[5] + vc[5]
        if cx * nx + cy * ny + cz * nz < 0:
            b, c = c, b
        self.groups[mat].extend((a, b, c))

    def add_revolved_profile(self, profile, segments, mat, uv_scale=42.0):
        """Revolve a list of (radius, y, nr, ny) around +Y (CCW viewed from +Y)."""
        rings = []
        for r, y, nr, ny in profile:
            ring = []
            for i in range(segments):
                a = 2.0 * math.pi * i / segments
                ca, sa = math.cos(a), math.sin(a)
                x, z = r * ca, r * sa
                nx, nz = nr * ca, nr * sa
                # Planar/cylindrical UV matching stone grain scale.
                if abs(ny) > 0.7:
                    u, v = x / uv_scale + 0.5, z / uv_scale + 0.5
                else:
                    u, v = (a * r) / uv_scale + 0.25, y / uv_scale + 0.25
                ring.append(self.add_vert((x, y, z), (nx, ny, nz), (u, v)))
            rings.append(ring)

        for r0, r1 in zip(rings, rings[1:]):
            for i in range(segments):
                j = (i + 1) % segments
                a, b = r0[i], r0[j]
                c, d = r1[j], r1[i]
                self.add_tri(mat, a, c, b)
                self.add_tri(mat, a, d, c)

    def add_cap_disk(self, cx, cz, y, radius, segments, mat, up=True, uv_scale=42.0):
        ny = 1.0 if up else -1.0
        center = self.add_vert(
            (cx, y, cz), (0.0, ny, 0.0), (cx / uv_scale + 0.5, cz / uv_scale + 0.5)
        )
        ring = []
        for i in range(segments):
            a = 2.0 * math.pi * i / segments
            x = cx + radius * math.cos(a)
            z = cz + radius * math.sin(a)
            ring.append(
                self.add_vert(
                    (x, y, z),
                    (0.0, ny, 0.0),
                    (x / uv_scale + 0.5, z / uv_scale + 0.5),
                )
            )
        for i in range(segments):
            j = (i + 1) % segments
            if up:
                self.add_tri(mat, center, ring[j], ring[i])
            else:
                self.add_tri(mat, center, ring[i], ring[j])

    def add_inlaid_dot(self, cx, cz, base_y, radius, height, segments=24, mat=1):
        """Gently domed inlaid stone dot proud of the shell/shale deck."""
        uv_scale = 24.0
        # Two rings + top center for a tactile bevelled cabochon dot.
        r_mid = radius * 0.86
        y_mid = base_y + height * 0.72
        y_top = base_y + height

        ring_bot = []
        ring_mid = []
        for i in range(segments):
            a = 2.0 * math.pi * i / segments
            ca, sa = math.cos(a), math.sin(a)
            xb, zb = cx + radius * ca, cz + radius * sa
            xm, zm = cx + r_mid * ca, cz + r_mid * sa
            # Side normal tilted outward & up
            n1 = _norm((ca * 0.88, 0.48, sa * 0.88))
            n2 = _norm((ca * 0.35, 0.94, sa * 0.35))
            ring_bot.append(
                self.add_vert(
                    (xb, base_y, zb), n1, (xb / uv_scale + 0.5, zb / uv_scale + 0.5)
                )
            )
            ring_mid.append(
                self.add_vert(
                    (xm, y_mid, zm), n2, (xm / uv_scale + 0.5, zm / uv_scale + 0.5)
                )
            )

        center = self.add_vert(
            (cx, y_top, cz), (0.0, 1.0, 0.0), (cx / uv_scale + 0.5, cz / uv_scale + 0.5)
        )
        for i in range(segments):
            j = (i + 1) % segments
            # Skirt
            self.add_tri(mat, ring_bot[i], ring_mid[j], ring_bot[j])
            self.add_tri(mat, ring_bot[i], ring_mid[i], ring_mid[j])
            # Dome cap
            self.add_tri(mat, center, ring_mid[j], ring_mid[i])

    def add_inlaid_ring(self, r_in, r_out, base_y, height, segments=48, mat=1):
        """Fine decorative inlaid ring encircling the five dots."""
        uv_scale = 32.0
        y_top = base_y + height
        rings = []
        specs = [
            (r_in, base_y, -0.9, 0.44),
            (r_in + 0.14, y_top, -0.25, 0.97),
            (r_out - 0.14, y_top, 0.25, 0.97),
            (r_out, base_y, 0.9, 0.44),
        ]
        for r, y, nr, ny in specs:
            ring = []
            for i in range(segments):
                a = 2.0 * math.pi * i / segments
                ca, sa = math.cos(a), math.sin(a)
                x, z = r * ca, r * sa
                n = _norm((nr * ca, ny, nr * sa))
                ring.append(
                    self.add_vert((x, y, z), n, (x / uv_scale + 0.5, z / uv_scale + 0.5))
                )
            rings.append(ring)

        for r0, r1 in zip(rings, rings[1:]):
            for i in range(segments):
                j = (i + 1) % segments
                self.add_tri(mat, r0[i], r1[j], r0[j])
                self.add_tri(mat, r0[i], r1[i], r1[j])


def _norm(v):
    l = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    return (v[0] / l, v[1] / l, v[2] / l) if l > 0 else (0.0, 1.0, 0.0)


def build_counter():
    mb = MeshBuilder()
    segs = 48

    # Profile from bottom edge up to top deck (in mm).
    # Diameter = 21.4 mm (radius 10.7 mm), height = 4.6 mm.
    profile = [
        (10.15, 0.00, 0.45, -0.89),
        (10.65, 0.42, 0.96, -0.28),
        (10.70, 2.20, 1.00, 0.00),
        (10.55, 3.65, 0.94, 0.34),
        (10.05, 4.30, 0.62, 0.78),
        (9.35, 4.60, 0.18, 0.98),
    ]
    mb.add_revolved_profile(profile, segs, mat=0, uv_scale=46.0)
    mb.add_cap_disk(0.0, 0.0, 0.0, 10.15, segs, mat=0, up=False, uv_scale=46.0)
    mb.add_cap_disk(0.0, 0.0, 4.60, 9.35, segs, mat=0, up=True, uv_scale=46.0)

    # Outer incised/inlaid ring.
    mb.add_inlaid_ring(7.45, 8.20, 4.56, 0.18, segments=segs, mat=1)

    # Traditional Ur five-dot quincunx inlay on the top face.
    dot_offset = 4.15
    mb.add_inlaid_dot(0.0, 0.0, 4.56, 1.65, 0.28, segments=24, mat=1)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            mb.add_inlaid_dot(
                sx * dot_offset / math.sqrt(2.0),
                sz * dot_offset / math.sqrt(2.0),
                4.56,
                1.42,
                0.25,
                segments=24,
                mat=1,
            )

    return mb


def write_glb(mb: MeshBuilder, path: Path):
    # Pack positions (metres), normals, UVs, and per-material indices.
    pos_buf = bytearray()
    norm_buf = bytearray()
    uv_buf = bytearray()

    mins = [float("inf")] * 3
    maxs = [float("-inf")] * 3

    for x, y, z, nx, ny, nz, u, v in mb.verts:
        mx, my, mz = x * 0.001, y * 0.001, z * 0.001
        mins[0], mins[1], mins[2] = min(mins[0], mx), min(mins[1], my), min(mins[2], mz)
        maxs[0], maxs[1], maxs[2] = max(maxs[0], mx), max(maxs[1], my), max(maxs[2], mz)
        pos_buf.extend(struct.pack("<3f", mx, my, mz))
        norm_buf.extend(struct.pack("<3f", nx, ny, nz))
        # pack_models.py flips v via `1 - uv[1]`, so store standard glTF V.
        uv_buf.extend(struct.pack("<2f", u, v))

    idx_bufs = []
    for grp in mb.groups:
        b = bytearray()
        for idx in grp:
            b.extend(struct.pack("<I", idx))
        idx_bufs.append(b)

    def align4(buf: bytearray):
        while len(buf) % 4 != 0:
            buf.append(0)

    bin_chunk = bytearray()
    buffer_views = []

    def push_view(data: bytearray, target: int):
        align4(bin_chunk)
        offset = len(bin_chunk)
        bin_chunk.extend(data)
        idx = len(buffer_views)
        buffer_views.append(
            {
                "buffer": 0,
                "byteOffset": offset,
                "byteLength": len(data),
                "target": target,
            }
        )
        return idx

    bv_pos = push_view(pos_buf, 34962)
    bv_norm = push_view(norm_buf, 34962)
    bv_uv = push_view(uv_buf, 34962)
    bv_idx0 = push_view(idx_bufs[0], 34963)
    bv_idx1 = push_view(idx_bufs[1], 34963)
    align4(bin_chunk)

    n_verts = len(mb.verts)
    doc = {
        "asset": {"version": "2.0", "generator": "RoyalGameOfUr generate_counter_glb.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Ur Counter", "mesh": 0}],
        "materials": [
            {"name": "Counter body"},
            {"name": "Counter inlay"},
        ],
        "buffers": [{"byteLength": len(bin_chunk)}],
        "bufferViews": buffer_views,
        "accessors": [
            {
                "bufferView": bv_pos,
                "componentType": 5126,
                "count": n_verts,
                "type": "VEC3",
                "min": mins,
                "max": maxs,
            },
            {
                "bufferView": bv_norm,
                "componentType": 5126,
                "count": n_verts,
                "type": "VEC3",
            },
            {
                "bufferView": bv_uv,
                "componentType": 5126,
                "count": n_verts,
                "type": "VEC2",
            },
            {
                "bufferView": bv_idx0,
                "componentType": 5125,
                "count": len(mb.groups[0]),
                "type": "SCALAR",
            },
            {
                "bufferView": bv_idx1,
                "componentType": 5125,
                "count": len(mb.groups[1]),
                "type": "SCALAR",
            },
        ],
        "meshes": [
            {
                "name": "UrCounterMesh",
                "primitives": [
                    {
                        "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                        "indices": 3,
                        "material": 0,
                        "mode": 4,
                    },
                    {
                        "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                        "indices": 4,
                        "material": 1,
                        "mode": 4,
                    },
                ],
            }
        ],
    }

    json_bytes = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "

    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_chunk)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total_len))
        f.write(struct.pack("<I4s", len(json_bytes), b"JSON"))
        f.write(json_bytes)
        f.write(struct.pack("<I4s", len(bin_chunk), b"BIN\x00"))
        f.write(bin_chunk)

    print(
        f"Wrote {path.name}: {n_verts} vertices, "
        f"{(len(mb.groups[0]) + len(mb.groups[1])) // 3} triangles, "
        f"{total_len} bytes"
    )


if __name__ == "__main__":
    write_glb(build_counter(), OUT)

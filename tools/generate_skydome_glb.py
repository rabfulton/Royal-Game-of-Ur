"""Generate assets/models/SkyDome.glb: a smooth inward-facing equirectangular UV sphere.

Rendering the visible 360-degree panorama directly on this mesh avoids Qt Quick 3D's
low-res cubemap prefilter mipmaps while SceneEnvironment.lightProbe handles IBL lighting.
"""

import json
import math
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets/models/SkyDome.glb"


def build_skydome(lon_segs=64, lat_segs=32, radius_m=2.2):
    positions = []
    normals = []
    uvs = []
    indices = []

    for j in range(lat_segs + 1):
        v = j / lat_segs  # 0 at zenith (+Y), 1 at nadir (-Y)
        theta = v * math.pi
        sin_t = math.sin(theta)
        cos_t = math.cos(theta)
        for i in range(lon_segs + 1):
            u = i / lon_segs
            # Center of image (u = 0.5) faces -Z (directly behind the Ur board!).
            phi = (u - 0.5) * 2.0 * math.pi
            x = radius_m * sin_t * math.sin(phi)
            y = radius_m * cos_t
            z = -radius_m * sin_t * math.cos(phi)
            positions.append((x, y, z))
            # Inward-facing normals (pointing toward the origin).
            nx, ny, nz = -sin_t * math.sin(phi), -cos_t, sin_t * math.cos(phi)
            normals.append((nx, ny, nz))
            # glTF V=0 is image top (zenith +Y); pack_models.py flips once to Qt V=1 at top!
            uvs.append((u, v))

    stride = lon_segs + 1
    for j in range(lat_segs):
        for i in range(lon_segs):
            a = j * stride + i
            b = a + 1
            c = a + stride
            d = c + 1
            # Inward winding (CCW viewed from inside the sphere).
            indices.extend((a, b, c))
            indices.extend((b, d, c))

    pos_buf = bytearray()
    norm_buf = bytearray()
    uv_buf = bytearray()
    idx_buf = bytearray()
    mins = [float("inf")] * 3
    maxs = [float("-inf")] * 3

    for p, n, uv in zip(positions, normals, uvs, strict=True):
        for k in range(3):
            mins[k] = min(mins[k], p[k])
            maxs[k] = max(maxs[k], p[k])
        pos_buf.extend(struct.pack("<3f", *p))
        norm_buf.extend(struct.pack("<3f", *n))
        uv_buf.extend(struct.pack("<2f", *uv))
    for idx in indices:
        idx_buf.extend(struct.pack("<I", idx))

    def align4(b):
        while len(b) % 4 != 0:
            b.append(0)

    bin_chunk = bytearray()
    views = []

    def push(data, target):
        align4(bin_chunk)
        off = len(bin_chunk)
        bin_chunk.extend(data)
        views.append({"buffer": 0, "byteOffset": off, "byteLength": len(data), "target": target})
        return len(views) - 1

    bv_pos = push(pos_buf, 34962)
    bv_norm = push(norm_buf, 34962)
    bv_uv = push(uv_buf, 34962)
    bv_idx = push(idx_buf, 34963)
    align4(bin_chunk)

    doc = {
        "asset": {"version": "2.0", "generator": "RoyalGameOfUr generate_skydome_glb.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "SkyDome", "mesh": 0}],
        "materials": [{"name": "Panorama"}],
        "buffers": [{"byteLength": len(bin_chunk)}],
        "bufferViews": views,
        "accessors": [
            {"bufferView": bv_pos, "componentType": 5126, "count": len(positions), "type": "VEC3", "min": mins, "max": maxs},
            {"bufferView": bv_norm, "componentType": 5126, "count": len(normals), "type": "VEC3"},
            {"bufferView": bv_uv, "componentType": 5126, "count": len(uvs), "type": "VEC2"},
            {"bufferView": bv_idx, "componentType": 5125, "count": len(indices), "type": "SCALAR"},
        ],
        "meshes": [
            {
                "name": "SkyDomeMesh",
                "primitives": [
                    {
                        "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                        "indices": 3,
                        "material": 0,
                        "mode": 4,
                    }
                ],
            }
        ],
    }

    jbytes = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0:
        jbytes += b" "
    total = 12 + 8 + len(jbytes) + 8 + len(bin_chunk)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    with OUT.open("wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(jbytes), b"JSON"))
        f.write(jbytes)
        f.write(struct.pack("<I4s", len(bin_chunk), b"BIN\x00"))
        f.write(bin_chunk)
    print(f"Wrote {OUT.name}: {len(positions)} verts, {len(indices)//3} tris, {total} bytes")


if __name__ == "__main__":
    build_skydome()

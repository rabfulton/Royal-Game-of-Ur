"""Bake crisp 2048x1024 PBR textures for BoardLite directly from Board.glb.

Outputs BoardLite_albedo.png, BoardLite_worn.png, BoardLite_normal.png and
BoardLite_roughness.png into assets/textures/ so builds embed them without
requiring NumPy/Pillow at CMake time.
"""

from pathlib import Path
import json
import math
import struct

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
GLB_PATH = ROOT / "assets/models/Board.glb"
TEX_DIR = ROOT / "assets/textures"
OUT_DIR = TEX_DIR

ATLAS_W = 2048
ATLAS_H = 1024

# Exact 12-vertex CCW outline of the board in (x, z) mm (viewed from +Y looking down,
# traversing outer perimeter so looking from outside goes left-to-right).
OUTLINE_XZ = [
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

# Top region in pixel coordinates (y_img=0 at top of PNG, corresponding to z=-55).
# Leave 6 px margin around the top footprint so mipmaps never bleed into the side strips.
TOP_X0, TOP_Y0 = 8, 8
TOP_W, TOP_H = 2032, 742  # 301x110 mm -> ~6.75 px/mm

# Side wall strip layout (12 edges split into two horizontal rows of 6 edges each).
# Each row spans ~464 mm across 2048 px with 8 px horizontal padding per edge.
SIDE_ROW_H = 106  # 24 mm -> ~4.42 px/mm
SIDE_ROWS_Y = (772, 902)  # Top y_img of strip 0 and strip 1
SIDE_PAD_X = 8
SIDE_PAD_Y = 4


def compute_side_rects():
    """Return list of (edge_idx, p0_xz, p1_xz, px0, py0, pw, ph) matching pack_models.py."""
    edges = []
    n = len(OUTLINE_XZ)
    for i in range(n):
        p0 = OUTLINE_XZ[i]
        p1 = OUTLINE_XZ[(i + 1) % n]
        length = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
        edges.append((i, p0, p1, length))

    # Row 0: edges 0..5 (front + right side = 464 mm), Row 1: edges 6..11 (back + left = 464 mm).
    rects = []
    for row_idx, group in enumerate((edges[:6], edges[6:])):
        total_mm = sum(e[3] for e in group)
        avail_px = ATLAS_W - SIDE_PAD_X * (len(group) + 1)
        scale = avail_px / total_mm
        cur_x = SIDE_PAD_X
        py0 = SIDE_ROWS_Y[row_idx]
        for idx, p0, p1, length in group:
            pw = max(4, int(round(length * scale)))
            if cur_x + pw > ATLAS_W - SIDE_PAD_X:
                pw = ATLAS_W - SIDE_PAD_X - cur_x
            rects.append((idx, p0, p1, cur_x, py0, pw, SIDE_ROW_H))
            cur_x += pw + SIDE_PAD_X
    return rects


def load_glb(path):
    raw = path.read_bytes()
    magic, version, size, length, chunk = struct.unpack_from("<4sIII4s", raw)
    assert (magic, version, size, chunk) == (b"glTF", 2, len(raw), b"JSON")
    doc = json.loads(raw[20 : 20 + length])
    data = memoryview(raw)[28 + length :]

    def view(index):
        item = doc["bufferViews"][index]
        start = item.get("byteOffset", 0)
        return data[start : start + item["byteLength"]]

    def read(index, kind):
        a = doc["accessors"][index]
        fmt = {5123: "H", 5125: "I", 5126: "f"}[a["componentType"]]
        count = {"VEC3": 3, "VEC2": 2, "SCALAR": 1}[kind]
        buf = view(a["bufferView"])[a.get("byteOffset", 0) :]
        arr = np.frombuffer(buf, dtype="<" + fmt).reshape(a["count"], count)
        return arr.astype(np.float32) if fmt == "f" else arr.astype(np.int32)

    images = {}
    for image in doc.get("images", []):
        name = image["name"].replace(" ", "")
        from io import BytesIO

        img = Image.open(BytesIO(bytes(view(image["bufferView"])))).convert("RGB")
        images[name] = np.asarray(img, dtype=np.float32) / 255.0

    pos_list, nrm_list, uv_list = [], [], []
    tri_idx_list, tri_mat_list = [], []
    for mesh in doc["meshes"]:
        for prim in mesh["primitives"]:
            attr = prim["attributes"]
            offset = sum(len(p) for p in pos_list)
            p = read(attr["POSITION"], "VEC3") * 1000.0
            n = read(attr["NORMAL"], "VEC3")
            uv = read(attr["TEXCOORD_0"], "VEC2")
            uv = np.stack([uv[:, 0], 1.0 - uv[:, 1]], axis=-1)
            idx = read(prim["indices"], "SCALAR").reshape(-1, 3) + offset
            pos_list.append(p)
            nrm_list.append(n)
            uv_list.append(uv)
            tri_idx_list.append(idx)
            tri_mat_list.append(np.full(len(idx), prim["material"], dtype=np.int32))

    positions = np.concatenate(pos_list, axis=0)
    normals = np.concatenate(nrm_list, axis=0)
    uvs = np.concatenate(uv_list, axis=0)
    tris = np.concatenate(tri_idx_list, axis=0)
    mats = np.concatenate(tri_mat_list, axis=0)

    # Compute per-vertex tangents & binormals matching pack_models.py.
    p0, p1, p2 = positions[tris[:, 0]], positions[tris[:, 1]], positions[tris[:, 2]]
    uv0, uv1, uv2 = uvs[tris[:, 0]], uvs[tris[:, 1]], uvs[tris[:, 2]]
    d1, d2 = p1 - p0, p2 - p0
    du1, dv1 = uv1[:, 0] - uv0[:, 0], uv1[:, 1] - uv0[:, 1]
    du2, dv2 = uv2[:, 0] - uv0[:, 0], uv2[:, 1] - uv0[:, 1]
    det = du1 * dv2 - du2 * dv1
    valid = np.abs(det) > 1e-10
    inv = np.where(valid, 1.0 / np.where(valid, det, 1.0), 0.0)[:, None]
    tri_t = (dv2[:, None] * d1 - dv1[:, None] * d2) * inv

    acc_t = np.zeros_like(positions)
    for c in range(3):
        np.add.at(acc_t, tris[:, c], tri_t)
    dot = np.sum(normals * acc_t, axis=-1, keepdims=True)
    tangents = acc_t - normals * dot
    t_len = np.linalg.norm(tangents, axis=-1, keepdims=True)
    fallback = np.where(np.abs(normals[:, 1:2]) < 0.9, [0.0, 1.0, 0.0], [1.0, 0.0, 0.0]).astype(np.float32)
    fb_t = np.cross(fallback, normals)
    fb_t /= np.maximum(np.linalg.norm(fb_t, axis=-1, keepdims=True), 1e-6)
    tangents = np.where(t_len > 1e-6, tangents / np.maximum(t_len, 1e-6), fb_t)
    binormals = np.cross(normals, tangents)
    binormals /= np.maximum(np.linalg.norm(binormals, axis=-1, keepdims=True), 1e-6)

    return positions, normals, tangents, binormals, uvs, tris, mats, images


def load_materials(glb_images):
    """Load fresh albedo, worn albedo, normal map (tangent space), roughness, and bump strength."""
    # Order: 0 Oiledtimber, 1 Bitumen, 2 Rivershell, 3 Lapis, 4 Redlimestone, 5 Ink
    specs = [
        ("Oiledtimber", True, 1.25, None, None),
        (None, False, 0.0, (0x24 / 255, 0x19 / 255, 0x17 / 255), 0.68),
        ("Rivershell", True, 1.15, None, None),
        ("Lapis", True, 1.30, None, None),
        ("Redlimestone", True, 1.30, None, None),
        (None, False, 0.0, (0x21 / 255, 0x16 / 255, 0x15 / 255), 0.70),
    ]
    materials = []
    for stone, has_worn, bump, flat_rgb, flat_rough in specs:
        if stone is None:
            materials.append({
                "fresh": np.array(flat_rgb, dtype=np.float32),
                "worn": np.array(flat_rgb, dtype=np.float32),
                "normal": None,
                "bump": 0.0,
                "rough": flat_rough,
            })
        else:
            fresh = glb_images[stone]
            worn_path = TEX_DIR / f"{stone}_worn.png"
            worn = np.asarray(Image.open(worn_path).convert("RGB"), dtype=np.float32) / 255.0 if has_worn else fresh
            nrm_img = np.asarray(Image.open(TEX_DIR / f"{stone}_normal.png").convert("RGB"), dtype=np.float32) / 255.0
            nrm = nrm_img * 2.0 - 1.0
            rgh_img = np.asarray(Image.open(TEX_DIR / f"{stone}_roughness.png").convert("L"), dtype=np.float32) / 255.0
            materials.append({
                "fresh": fresh,
                "worn": worn,
                "normal": nrm,
                "bump": bump,
                "rough": rgh_img,
            })
    return materials


def sample_bilinear_rgb(tex, u, v):
    h, w = tex.shape[:2]
    fx = (u % 1.0) * w - 0.5
    fy = ((1.0 - (v % 1.0)) % 1.0) * h - 0.5
    x0 = np.floor(fx).astype(np.int32) % w
    y0 = np.floor(fy).astype(np.int32) % h
    x1 = (x0 + 1) % w
    y1 = (y0 + 1) % h
    tx = (fx - np.floor(fx))[:, None]
    ty = (fy - np.floor(fy))[:, None]
    c00 = tex[y0, x0]
    c10 = tex[y0, x1]
    c01 = tex[y1, x0]
    c11 = tex[y1, x1]
    return (c00 * (1 - tx) + c10 * tx) * (1 - ty) + (c01 * (1 - tx) + c11 * tx) * ty


def sample_bilinear_gray(tex, u, v):
    h, w = tex.shape[:2]
    fx = (u % 1.0) * w - 0.5
    fy = ((1.0 - (v % 1.0)) % 1.0) * h - 0.5
    x0 = np.floor(fx).astype(np.int32) % w
    y0 = np.floor(fy).astype(np.int32) % h
    x1 = (x0 + 1) % w
    y1 = (y0 + 1) % h
    tx = fx - np.floor(fx)
    ty = fy - np.floor(fy)
    return ((tex[y0, x0] * (1 - tx) + tex[y0, x1] * tx) * (1 - ty)
            + (tex[y1, x0] * (1 - tx) + tex[y1, x1] * tx) * ty)


def rasterize_orthographic(
    positions, normals, tangents, binormals, uvs, tris, mats, materials,
    width, height, proj_fn, face_t, face_b, face_n, z_min=-1e9, z_max=1e9,
    min_dot_n=0.05, ss=2
):
    """Orthographically rasterize Board.glb onto a (height, width) tile with supersampling."""
    sw, sh = width * ss, height * ss
    # Project all vertices into (sx, sy, depth)
    sx, sy, depth = proj_fn(positions, sw, sh)

    # Filter triangles facing the projection normal and overlapping depth/viewport.
    fn = (normals[tris[:, 0]] + normals[tris[:, 1]] + normals[tris[:, 2]]) / 3.0
    dots = fn[:, 0] * face_n[0] + fn[:, 1] * face_n[1] + fn[:, 2] * face_n[2]
    td0, td1, td2 = depth[tris[:, 0]], depth[tris[:, 1]], depth[tris[:, 2]]
    tmax_d = np.maximum(np.maximum(td0, td1), td2)
    tmin_d = np.minimum(np.minimum(td0, td1), td2)

    x0, x1, x2 = sx[tris[:, 0]], sx[tris[:, 1]], sx[tris[:, 2]]
    y0, y1, y2 = sy[tris[:, 0]], sy[tris[:, 1]], sy[tris[:, 2]]
    xmin = np.minimum(np.minimum(x0, x1), x2)
    xmax = np.maximum(np.maximum(x0, x1), x2)
    ymin = np.minimum(np.minimum(y0, y1), y2)
    ymax = np.maximum(np.maximum(y0, y1), y2)

    keep = (
        (dots > min_dot_n)
        & (tmax_d >= z_min)
        & (tmin_d <= z_max)
        & (xmax >= 0)
        & (xmin <= sw)
        & (ymax >= 0)
        & (ymin <= sh)
    )
    active_ids = np.nonzero(keep)[0]

    zbuf = np.full((sh, sw), -1e9, dtype=np.float32)
    tri_buf = np.full((sh, sw), -1, dtype=np.int32)
    bary_u = np.zeros((sh, sw), dtype=np.float32)
    bary_v = np.zeros((sh, sw), dtype=np.float32)

    # Sort back-to-front by max depth not needed because we do exact per-pixel z-test.
    for tid in active_ids:
        ax, ay = float(x0[tid]), float(y0[tid])
        bx, by = float(x1[tid]), float(y1[tid])
        cx, cy = float(x2[tid]), float(y2[tid])
        area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        if abs(area) < 1e-6:
            continue
        ix0 = max(0, int(math.floor(min(ax, bx, cx))))
        ix1 = min(sw - 1, int(math.floor(max(ax, bx, cx))))
        iy0 = max(0, int(math.floor(min(ay, by, cy))))
        iy1 = min(sh - 1, int(math.floor(max(ay, by, cy))))
        if ix0 > ix1 or iy0 > iy1:
            continue

        px = np.arange(ix0, ix1 + 1, dtype=np.float32) + 0.5
        py = np.arange(iy0, iy1 + 1, dtype=np.float32) + 0.5
        inv_area = 1.0 / area
        # Edge functions evaluated as outer sum (very fast in NumPy for small triangles!).
        w0 = ((bx - px)[None, :] * (cy - py)[:, None] - (by - py)[:, None] * (cx - px)[None, :]) * inv_area
        w1 = ((cx - px)[None, :] * (ay - py)[:, None] - (cy - py)[:, None] * (ax - px)[None, :]) * inv_area
        w2 = 1.0 - w0 - w1
        inside = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
        if not np.any(inside):
            continue

        z_val = w0 * td0[tid] + w1 * td1[tid] + w2 * td2[tid]
        sub_z = zbuf[iy0 : iy1 + 1, ix0 : ix1 + 1]
        hit = inside & (z_val > sub_z) & (z_val >= z_min) & (z_val <= z_max)
        if not np.any(hit):
            continue
        sub_z[hit] = z_val[hit]
        tri_buf[iy0 : iy1 + 1, ix0 : ix1 + 1][hit] = tid
        bary_u[iy0 : iy1 + 1, ix0 : ix1 + 1][hit] = w1[hit]
        bary_v[iy0 : iy1 + 1, ix0 : ix1 + 1][hit] = w2[hit]

    # Shade all covered supersampled pixels in vectorized batches by material!
    fresh_buf = np.zeros((sh, sw, 3), dtype=np.float32)
    worn_buf = np.zeros((sh, sw, 3), dtype=np.float32)
    nrm_buf = np.zeros((sh, sw, 3), dtype=np.float32)
    nrm_buf[:, :, 2] = 1.0  # Flat tangent-space normal default
    rough_buf = np.full((sh, sw), 0.68, dtype=np.float32)
    mask_buf = tri_buf >= 0

    ys, xs = np.nonzero(mask_buf)
    if len(xs) > 0:
        tids = tri_buf[ys, xs]
        w1 = bary_u[ys, xs]
        w2 = bary_v[ys, xs]
        w0 = 1.0 - w1 - w2

        i0, i1, i2 = tris[tids, 0], tris[tids, 1], tris[tids, 2]
        interp_uv = w0[:, None] * uvs[i0] + w1[:, None] * uvs[i1] + w2[:, None] * uvs[i2]
        interp_n = w0[:, None] * normals[i0] + w1[:, None] * normals[i1] + w2[:, None] * normals[i2]
        interp_n /= np.maximum(np.linalg.norm(interp_n, axis=-1, keepdims=True), 1e-6)
        interp_t = w0[:, None] * tangents[i0] + w1[:, None] * tangents[i1] + w2[:, None] * tangents[i2]
        interp_t /= np.maximum(np.linalg.norm(interp_t, axis=-1, keepdims=True), 1e-6)
        interp_b = w0[:, None] * binormals[i0] + w1[:, None] * binormals[i1] + w2[:, None] * binormals[i2]
        interp_b /= np.maximum(np.linalg.norm(interp_b, axis=-1, keepdims=True), 1e-6)

        px_mats = mats[tids]
        for m_id, mat in enumerate(materials):
            sel = px_mats == m_id
            if not np.any(sel):
                continue
            my, mx = ys[sel], xs[sel]
            u_s, v_s = interp_uv[sel, 0], interp_uv[sel, 1]
            if mat["normal"] is None:
                fresh_buf[my, mx] = mat["fresh"]
                worn_buf[my, mx] = mat["worn"]
                rough_buf[my, mx] = mat["rough"]
                world_n = interp_n[sel]
            else:
                fresh_buf[my, mx] = sample_bilinear_rgb(mat["fresh"], u_s, v_s)
                worn_buf[my, mx] = sample_bilinear_rgb(mat["worn"], u_s, v_s)
                rough_buf[my, mx] = sample_bilinear_gray(mat["rough"], u_s, v_s)
                ts_n = sample_bilinear_rgb(mat["normal"], u_s, v_s)
                ts_n[:, 0] *= mat["bump"]
                ts_n[:, 1] *= mat["bump"]
                ts_n /= np.maximum(np.linalg.norm(ts_n, axis=-1, keepdims=True), 1e-6)
                world_n = (
                    interp_t[sel] * ts_n[:, 0:1]
                    + interp_b[sel] * ts_n[:, 1:2]
                    + interp_n[sel] * ts_n[:, 2:3]
                )
                world_n /= np.maximum(np.linalg.norm(world_n, axis=-1, keepdims=True), 1e-6)

            # Project world_n into the baked face's (face_t, face_b, face_n) tangent space.
            tn_x = world_n @ face_t
            tn_y = world_n @ face_b
            tn_z = np.maximum(0.15, world_n @ face_n)
            tn = np.stack([tn_x, tn_y, tn_z], axis=-1)
            tn /= np.maximum(np.linalg.norm(tn, axis=-1, keepdims=True), 1e-6)
            nrm_buf[my, mx] = tn

    # Downsample ss x ss -> 1x1 (area-weighted over covered samples so edges stay clean).
    cov = mask_buf.astype(np.float32).reshape(height, ss, width, ss).sum(axis=(1, 3))
    denom = np.maximum(cov, 1.0)
    fresh_out = (fresh_buf * mask_buf[:, :, None]).reshape(height, ss, width, ss, 3).sum(axis=(1, 3)) / denom[:, :, None]
    worn_out = (worn_buf * mask_buf[:, :, None]).reshape(height, ss, width, ss, 3).sum(axis=(1, 3)) / denom[:, :, None]
    rough_out = (rough_buf * mask_buf).reshape(height, ss, width, ss).sum(axis=(1, 3)) / denom
    nrm_out = (nrm_buf * mask_buf[:, :, None]).reshape(height, ss, width, ss, 3).sum(axis=(1, 3))
    nrm_len = np.linalg.norm(nrm_out, axis=-1, keepdims=True)
    nrm_out = np.where(nrm_len > 1e-5, nrm_out / np.maximum(nrm_len, 1e-5), [0.0, 0.0, 1.0])
    cov_mask = cov > 0
    return fresh_out, worn_out, nrm_out, rough_out, cov_mask


def dilate_padding(fresh, worn, nrm, rough, mask, iterations=6):
    """Bleed boundary texels outward into uncovered padding pixels to prevent mip seams."""
    f, w, n, r, m = fresh.copy(), worn.copy(), nrm.copy(), rough.copy(), mask.copy()
    for _ in range(iterations):
        uncovered = ~m
        if not np.any(uncovered):
            break
        acc_f = np.zeros_like(f)
        acc_w = np.zeros_like(w)
        acc_n = np.zeros_like(n)
        acc_r = np.zeros_like(r)
        cnt = np.zeros(m.shape, dtype=np.float32)
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            sm = np.roll(np.roll(m, dy, axis=0), dx, axis=1)
            if dy == 1:
                sm[0, :] = False
            elif dy == -1:
                sm[-1, :] = False
            if dx == 1:
                sm[:, 0] = False
            elif dx == -1:
                sm[:, -1] = False
            sf = np.roll(np.roll(f, dy, axis=0), dx, axis=1)
            sw_ = np.roll(np.roll(w, dy, axis=0), dx, axis=1)
            sn = np.roll(np.roll(n, dy, axis=0), dx, axis=1)
            sr = np.roll(np.roll(r, dy, axis=0), dx, axis=1)
            mf = sm.astype(np.float32)
            acc_f += sf * mf[:, :, None]
            acc_w += sw_ * mf[:, :, None]
            acc_n += sn * mf[:, :, None]
            acc_r += sr * mf
            cnt += mf
        fill = uncovered & (cnt > 0)
        if not np.any(fill):
            break
        f[fill] = acc_f[fill] / cnt[fill, None]
        w[fill] = acc_w[fill] / cnt[fill, None]
        nf = acc_n[fill] / cnt[fill, None]
        nf /= np.maximum(np.linalg.norm(nf, axis=-1, keepdims=True), 1e-6)
        n[fill] = nf
        r[fill] = acc_r[fill] / cnt[fill]
        m[fill] = True
    return f, w, n, r, m


def main():
    print("Loading Board.glb...")
    positions, normals, tangents, binormals, uvs, tris, mats, glb_images = load_glb(GLB_PATH)
    materials = load_materials(glb_images)

    atlas_fresh = np.full((ATLAS_H, ATLAS_W, 3), (0x24 / 255, 0x19 / 255, 0x17 / 255), dtype=np.float32)
    atlas_worn = atlas_fresh.copy()
    atlas_nrm = np.zeros((ATLAS_H, ATLAS_W, 3), dtype=np.float32)
    atlas_nrm[:, :, 2] = 1.0
    atlas_rough = np.full((ATLAS_H, ATLAS_W), 0.68, dtype=np.float32)
    atlas_mask = np.zeros((ATLAS_H, ATLAS_W), dtype=bool)

    # 1. Bake Top surface (y looking down from +Y):
    # u goes +X (-150.5 -> +150.5), y_img goes +Z (-55.0 -> +55.0), so v goes -Z.
    # T = (1, 0, 0), N = (0, 1, 0), B = N x T = (0, 0, -1).
    print("Baking top surface (2032x742 @ 2x SSAA)...")

    def top_proj(pos, sw, sh):
        sx = (pos[:, 0] + 150.5) / 301.0 * sw
        sy = (pos[:, 2] + 55.0) / 110.0 * sh
        depth = pos[:, 1]
        return sx, sy, depth

    tf, tw, tn, tr, tm = rasterize_orthographic(
        positions, normals, tangents, binormals, uvs, tris, mats, materials,
        TOP_W, TOP_H, top_proj,
        face_t=np.array([1.0, 0.0, 0.0], dtype=np.float32),
        face_b=np.array([0.0, 0.0, -1.0], dtype=np.float32),
        face_n=np.array([0.0, 1.0, 0.0], dtype=np.float32),
        z_min=18.0, z_max=25.0, min_dot_n=0.05, ss=2,
    )
    atlas_fresh[TOP_Y0 : TOP_Y0 + TOP_H, TOP_X0 : TOP_X0 + TOP_W] = tf
    atlas_worn[TOP_Y0 : TOP_Y0 + TOP_H, TOP_X0 : TOP_X0 + TOP_W] = tw
    atlas_nrm[TOP_Y0 : TOP_Y0 + TOP_H, TOP_X0 : TOP_X0 + TOP_W] = tn
    atlas_rough[TOP_Y0 : TOP_Y0 + TOP_H, TOP_X0 : TOP_X0 + TOP_W] = tr
    atlas_mask[TOP_Y0 : TOP_Y0 + TOP_H, TOP_X0 : TOP_X0 + TOP_W] = tm

    # 2. Bake all 12 side frieze walls:
    print("Baking 12 side frieze walls @ 2x SSAA...")
    for idx, p0, p1, px0, py0, pw, ph in compute_side_rects():
        dx, dz = p1[0] - p0[0], p1[1] - p0[1]
        length = math.hypot(dx, dz)
        tx, tz = dx / length, dz / length
        # Outward normal for CCW outline in (x, z) when viewed from +Y:
        # e.g. front wall (+X) has outward normal (0, 0, +1) = (-tz, 0, +tx).
        nx, nz = -tz, tx
        face_t = np.array([tx, 0.0, tz], dtype=np.float32)
        face_b = np.array([0.0, 1.0, 0.0], dtype=np.float32)
        face_n = np.array([nx, 0.0, nz], dtype=np.float32)
        wall_d = p0[0] * nx + p0[1] * nz

        def side_proj(pos, sw, sh, p0=p0, tx=tx, tz=tz, nx=nx, nz=nz, length=length, wall_d=wall_d):
            along = (pos[:, 0] - p0[0]) * tx + (pos[:, 2] - p0[1]) * tz
            sx = along / length * sw
            sy = (24.0 - pos[:, 1]) / 24.0 * sh
            depth = pos[:, 0] * nx + pos[:, 2] * nz - wall_d
            return sx, sy, depth

        sf, sw_, sn, sr, sm = rasterize_orthographic(
            positions, normals, tangents, binormals, uvs, tris, mats, materials,
            pw, ph, side_proj,
            face_t=face_t, face_b=face_b, face_n=face_n,
            z_min=-2.2, z_max=1.5, min_dot_n=0.05, ss=2,
        )
        atlas_fresh[py0 : py0 + ph, px0 : px0 + pw] = sf
        atlas_worn[py0 : py0 + ph, px0 : px0 + pw] = sw_
        atlas_nrm[py0 : py0 + ph, px0 : px0 + pw] = sn
        atlas_rough[py0 : py0 + ph, px0 : px0 + pw] = sr
        atlas_mask[py0 : py0 + ph, px0 : px0 + pw] = sm

    print("Dilating padding gutters...")
    atlas_fresh, atlas_worn, atlas_nrm, atlas_rough, _ = dilate_padding(
        atlas_fresh, atlas_worn, atlas_nrm, atlas_rough, atlas_mask, iterations=6
    )

    def save_rgb(arr, name):
        u8 = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
        Image.fromarray(u8, mode="RGB").save(OUT_DIR / name, optimize=True)
        print("Wrote", OUT_DIR / name)

    def save_gray(arr, name):
        u8 = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
        Image.fromarray(u8, mode="L").save(OUT_DIR / name, optimize=True)
        print("Wrote", OUT_DIR / name)

    save_rgb(atlas_fresh, "BoardLite_albedo.png")
    save_rgb(atlas_worn, "BoardLite_worn.png")
    save_rgb(atlas_nrm * 0.5 + 0.5, "BoardLite_normal.png")
    save_gray(atlas_rough, "BoardLite_roughness.png")


if __name__ == "__main__":
    main()

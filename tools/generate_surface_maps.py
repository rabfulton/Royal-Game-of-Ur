"""Generate tactile PBR normal, roughness, patina, table, and Mesopotamia environment textures.

Outputs compact PNG maps into assets/textures/ so both Linux and Windows builds
embed them via Qt resources without requiring NumPy/Pillow at build time.
"""

from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SRC_MODELS = ROOT / "build/models"
OUT = ROOT / "assets/textures"
OUT.mkdir(parents=True, exist_ok=True)


def periodic_field(rng, n, nx, ny):
    a = rng.standard_normal((ny, nx)).astype(np.float32)

    def expand(data, cells):
        u = np.arange(n, dtype=np.float32) * cells / n
        i = np.floor(u).astype(np.int32)
        t = (u - i).astype(np.float32)
        t = (t * t * (3.0 - 2.0 * t))[:, None]
        return data[i] * (1.0 - t) + data[(i + 1) % cells] * t

    return expand(expand(a, ny).T, nx).T


def fbm(rng, n, octaves=(4, 8, 16, 32, 64, 128)):
    acc = np.zeros((n, n), dtype=np.float32)
    amp_sum = 0.0
    for k, freq in enumerate(octaves):
        amp = 0.5 ** k
        acc += periodic_field(rng, n, min(freq, n), min(freq, n)) * amp
        amp_sum += amp
    return acc / amp_sum


def height_to_normal(height, strength=3.0):
    """Convert periodic 2D height field in [0,1] to an OpenGL/Qt tangent-space normal map."""
    gx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5 * strength
    gy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5 * strength
    nx = -gx
    ny = gy  # Qt Quick 3D +Y up normal map convention (V flipped in pack_models.py)
    nz = np.ones_like(height)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([nx * inv_len * 0.5 + 0.5, ny * inv_len * 0.5 + 0.5, nz * inv_len * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def box_blur(arr, passes=2):
    out = arr
    for _ in range(passes):
        out = (
            out
            + np.roll(out, 1, axis=0)
            + np.roll(out, -1, axis=0)
            + np.roll(out, 1, axis=1)
            + np.roll(out, -1, axis=1)
        ) * 0.2
    return out


def add_micro_scratches(rng, n, count, length_range, intensity=0.06):
    """Generate delicate, soft-edged wear scuffs on shell/wood from years of play."""
    canvas = np.zeros((n, n), dtype=np.float32)
    for _ in range(count):
        x0 = rng.uniform(0, n)
        y0 = rng.uniform(0, n)
        ang = rng.uniform(0, 2 * np.pi)
        length = rng.uniform(*length_range)
        steps = max(8, int(length * 1.4))
        t = np.linspace(0.0, 1.0, steps, dtype=np.float32)
        curve = rng.uniform(-3.0, 3.0)
        xs = (x0 + np.cos(ang) * length * t - np.sin(ang) * curve * np.sin(np.pi * t)).astype(np.int32) % n
        ys = (y0 + np.sin(ang) * length * t + np.cos(ang) * curve * np.sin(np.pi * t)).astype(np.int32) % n
        fade = np.sin(np.pi * t)
        canvas[ys, xs] = np.minimum(canvas[ys, xs], -intensity * fade)
    return box_blur(canvas, passes=2)


def save_rgb(arr, name):
    Image.fromarray(arr, mode="RGB").save(OUT / name, optimize=True)


def save_gray(arr_f01, name):
    u8 = np.clip(arr_f01 * 255.0, 0, 255).astype(np.uint8)
    Image.fromarray(u8, mode="L").save(OUT / name, optimize=True)


def process_inlay_material(name, seed, normal_strength, rough_base, rough_span,
                           scratches=0, patina_warmth=0.0, patina_darken=0.0, size=512):
    src_path = SRC_MODELS / f"{name}.png"
    img = Image.open(src_path).convert("RGB").resize((size, size), Image.Resampling.LANCZOS)
    rgb = np.asarray(img, dtype=np.float32) / 255.0
    lum = 0.299 * rgb[:, :, 0] + 0.587 * rgb[:, :, 1] + 0.114 * rgb[:, :, 2]

    rng = np.random.default_rng(seed)
    fine = fbm(rng, size, (8, 16, 32, 64, 128))
    micro = periodic_field(rng, size, 128, 128)
    broad = periodic_field(rng, size, 6, 6)

    # Combine albedo luminance detail + mineral micro-relief + optional wear scratches.
    height = lum * 0.65 + (fine * 0.5 + 0.5) * 0.25 + (micro * 0.5 + 0.5) * 0.10
    scratch_map = np.zeros((size, size), dtype=np.float32)
    if scratches > 0:
        scratch_map = add_micro_scratches(rng, size, scratches, (14, 72), intensity=0.08)
        height += scratch_map * 0.7

    # Normalize height subtly for clean relief.
    h_min, h_max = float(height.min()), float(height.max())
    height_n = (height - h_min) / max(1e-5, h_max - h_min)
    normal = height_to_normal(height_n, strength=normal_strength)
    save_rgb(normal, f"{name}_normal.png")

    # Roughness: crevices & scuffs are rougher; smooth high spots are hand-burnished.
    rough = rough_base + (0.5 - height_n) * rough_span + np.clip(-scratch_map * 1.5, 0.0, 0.16)
    rough = np.clip(rough + broad * 0.06, 0.12, 0.92)
    save_gray(rough, f"{name}_roughness.png")

    # Optional "Well-Played" lived-in patina albedo variant.
    if patina_warmth > 0.0 or patina_darken > 0.0:
        crevice = np.clip(0.58 - height_n, 0.0, 1.0)
        wear_stain = np.clip(broad * 0.5 + 0.5, 0.0, 1.0)
        worn = rgb.copy()
        # Warm amber age patina + subtle mineral dust settled into fine pores.
        amber = np.array([0.82, 0.69, 0.48], dtype=np.float32)
        dust = np.array([0.27, 0.21, 0.15], dtype=np.float32)
        worn = worn * (1.0 - patina_warmth * (0.4 + 0.6 * wear_stain)[:, :, None]) \
             + amber * (patina_warmth * (0.4 + 0.6 * wear_stain)[:, :, None])
        dust_mask = np.clip(crevice * patina_darken + np.clip(-scratch_map * 1.4, 0.0, 0.14), 0.0, 0.42)
        worn = worn * (1.0 - dust_mask[:, :, None]) + dust * dust_mask[:, :, None]
        save_rgb(np.clip(worn * 255.0, 0, 255).astype(np.uint8), f"{name}_worn.png")


def generate_furnishing_maps(size=512):
    rng = np.random.default_rng(2601)
    y, x = np.mgrid[:size, :size].astype(np.float32) / size
    grain = fbm(rng, size, (6, 12, 24, 48))
    radius = np.hypot(x - 0.44, y - 0.93) + 0.009 * grain
    rings = np.sin(2 * np.pi * (radius * 41 + 0.32 * np.sin(radius * 47) + 0.21 * grain))
    pores = rng.normal(0, 0.055, (size, size))
    tone = 0.99 + 0.05 * grain + pores - 0.11 * np.maximum(0, rings) ** 3
    save_rgb((tone[:, :, None] * [158, 114, 73]).clip(0, 255).astype(np.uint8), "Endgrain.png")

    # Irregular throwing marks and speckles in a neutral clay slip, tinted per vessel.
    wheel = periodic_field(rng, size, 3, 104)
    clay = 206 + 11 * grain + 6 * wheel + 180 * pores
    save_rgb(np.repeat(clay[:, :, None], 3, axis=2).clip(0, 255).astype(np.uint8), "Clay.png")
    save_rgb(height_to_normal(0.5 + 0.05 * wheel + pores, strength=2.2), "Clay_normal.png")

    # Emission along the wick, from the blue base to the amber tip.
    stops = [0, 0.06, 0.19, 0.43, 0.74, 1]
    colors = np.array([[82, 48, 60], [133, 139, 196], [255, 216, 138], [255, 182, 62],
                       [251, 106, 23], [221, 54, 9]])
    flame = np.stack([np.interp(1-y[:, :8], stops, c) for c in colors.T], axis=-1)
    save_rgb(flame.astype(np.uint8), "Flame.png")

    # Quiet studio cove below the gallery lights.
    glow = np.exp(-((y - 0.55) / 0.16) ** 2)
    studio = (0.18 + 0.82 * glow[:, :16, None]) * [94, 89, 84]
    save_rgb(studio.astype(np.uint8), "Studio.png")

    # Flax threads alternate over and under their neighbours.
    weave = np.cos(2*np.pi*32*x) * np.cos(2*np.pi*32*y)
    flax = (0.8 + 0.14*weave + pores)[:, :, None] * [255, 237, 216]
    save_rgb(flax.clip(0, 255).astype(np.uint8), "Linen.png")


def _carve_table_features(rng, size, n_planks, band_h):
    """Carve crisp physical scratches, seasoning checks, and dice dings into a heightfield.

    Returns (depression, lip, roughness_boost, cavity_ao) arrays in float32.
    Uses exact local distance fields (no box blur) so normal and height maps read
    as real physical depressions with sunlit shoulders rather than painted lines.
    """
    depression = np.zeros((size, size), dtype=np.float32)
    lip = np.zeros((size, size), dtype=np.float32)
    rough_boost = np.zeros((size, size), dtype=np.float32)
    cavity_ao = np.zeros((size, size), dtype=np.float32)

    def add_stroke(x0, y0, length, angle, bend, half_w, depth, ao_scale, rough_scale, y_min, y_max):
        n_seg = max(6, int(length / 10.0))
        ts = np.linspace(0.0, 1.0, n_seg + 1, dtype=np.float32)
        ca, sa = float(np.cos(angle)), float(np.sin(angle))
        px = x0 + ca * length * ts - sa * bend * np.sin(np.pi * ts)
        py = y0 + sa * length * ts + ca * bend * np.sin(np.pi * ts)
        py = np.clip(py, y_min + half_w * 2.6, y_max - half_w * 2.6)

        pad = int(np.ceil(half_w * 3.0)) + 2
        iy0 = max(y_min, int(np.floor(py.min())) - pad)
        iy1 = min(y_max, int(np.ceil(py.max())) + pad + 1)
        ix0 = int(np.floor(px.min())) - pad
        ix1 = int(np.ceil(px.max())) + pad + 1
        if iy1 <= iy0 or ix1 <= ix0:
            return

        gy = np.arange(iy0, iy1, dtype=np.float32)[:, None]
        gx = np.arange(ix0, ix1, dtype=np.float32)[None, :]
        min_d2 = np.full((iy1 - iy0, ix1 - ix0), 1e9, dtype=np.float32)
        best_t = np.zeros_like(min_d2)

        for k in range(n_seg):
            ax, ay = float(px[k]), float(py[k])
            bx, by = float(px[k + 1]), float(py[k + 1])
            dx, dy = bx - ax, by - ay
            seg_len2 = max(1e-5, dx * dx + dy * dy)
            u = np.clip(((gx - ax) * dx + (gy - ay) * dy) / seg_len2, 0.0, 1.0)
            cx = ax + u * dx
            cy = ay + u * dy
            d2 = (gx - cx) ** 2 + (gy - cy) ** 2
            closer = d2 < min_d2
            min_d2 = np.where(closer, d2, min_d2)
            best_t = np.where(closer, (k + u) / n_seg, best_t)

        dist = np.sqrt(min_d2)
        taper = np.maximum(0.0, np.sin(np.pi * np.clip(best_t, 0.0, 1.0))) ** 0.55
        u = dist / half_w
        inside = np.clip(1.0 - u * u, 0.0, 1.0) ** 1.35
        groove = depth * taper * inside
        shoulder = depth * 0.16 * taper * np.exp(-((u - 1.28) / 0.42) ** 2)
        trough = np.clip(1.0 - (dist / (half_w * 0.92)) ** 2, 0.0, 1.0) * taper

        xs = np.arange(ix0, ix1, dtype=np.int32) % size
        depression[iy0:iy1, xs] = np.maximum(depression[iy0:iy1, xs], groove)
        lip[iy0:iy1, xs] = np.maximum(lip[iy0:iy1, xs], shoulder)
        rough_boost[iy0:iy1, xs] = np.maximum(rough_boost[iy0:iy1, xs], trough * rough_scale)
        cavity_ao[iy0:iy1, xs] = np.maximum(cavity_ao[iy0:iy1, xs], trough * ao_scale)

    def add_ding(cx, cy, rx, ry, angle, depth, tri_weight, y_min, y_max):
        rmax = max(rx, ry)
        pad = int(np.ceil(rmax * 2.8)) + 2
        iy0 = max(y_min, int(np.floor(cy)) - pad)
        iy1 = min(y_max, int(np.ceil(cy)) + pad + 1)
        ix0 = int(np.floor(cx)) - pad
        ix1 = int(np.ceil(cx)) + pad + 1
        if iy1 <= iy0 or ix1 <= ix0:
            return
        gy = np.arange(iy0, iy1, dtype=np.float32)[:, None] - cy
        gx = np.arange(ix0, ix1, dtype=np.float32)[None, :] - cx
        ca, sa = float(np.cos(angle)), float(np.sin(angle))
        lx = (gx * ca + gy * sa) / rx
        ly = (-gx * sa + gy * ca) / ry
        r = np.sqrt(lx * lx + ly * ly)
        # Subtle tetrahedral corner dent modulation for organic dice impacts.
        theta = np.arctan2(ly, lx)
        u = r / (1.0 + tri_weight * np.cos(3.0 * theta))
        bowl = depth * (np.clip(1.0 - u * u, 0.0, 1.0) ** 1.55)
        rim = depth * 0.18 * np.exp(-((u - 1.18) / 0.38) ** 2)
        trough = np.clip(1.0 - (u / 0.9) ** 2, 0.0, 1.0)

        xs = np.arange(ix0, ix1, dtype=np.int32) % size
        depression[iy0:iy1, xs] = np.maximum(depression[iy0:iy1, xs], bowl)
        lip[iy0:iy1, xs] = np.maximum(lip[iy0:iy1, xs], rim)
        rough_boost[iy0:iy1, xs] = np.maximum(rough_boost[iy0:iy1, xs], trough * 0.18)
        cavity_ao[iy0:iy1, xs] = np.maximum(cavity_ao[iy0:iy1, xs], trough * 0.14)

    for p in range(n_planks):
        y_min = p * band_h + 14
        y_max = (p + 1) * band_h - 14
        # 1) Fine carved scratches and board-sliding scuffs (tapered V/U grooves).
        for _ in range(28):
            x0 = rng.uniform(0, size)
            y0 = rng.uniform(y_min + 20, y_max - 20)
            length = rng.uniform(22.0, 130.0)
            angle = rng.normal(0.0, 0.28) if rng.random() < 0.72 else rng.uniform(-1.2, 1.2)
            bend = rng.uniform(-7.0, 7.0)
            half_w = rng.uniform(1.2, 2.7)
            depth = rng.uniform(0.14, 0.30)
            add_stroke(x0, y0, length, angle, bend, half_w, depth, 0.16, 0.22, y_min, y_max)

        # 2) Crisp longitudinal dry-seasoning checks following the wood grain.
        for _ in range(7):
            x0 = rng.uniform(0, size)
            y0 = rng.uniform(y_min + 18, y_max - 18)
            length = rng.uniform(55.0, 190.0)
            angle = rng.normal(0.0, 0.045)
            bend = rng.uniform(-3.0, 3.0)
            half_w = rng.uniform(0.95, 1.65)
            depth = rng.uniform(0.28, 0.44)
            add_stroke(x0, y0, length, angle, bend, half_w, depth, 0.28, 0.28, y_min, y_max)

        # 3) Subtle tetrahedral dice dings and small impact dents in the cedar.
        for _ in range(36):
            cx = rng.uniform(0, size)
            cy = rng.uniform(y_min + 16, y_max - 16)
            rx = rng.uniform(2.6, 6.2)
            ry = rx * rng.uniform(0.65, 1.15)
            angle = rng.uniform(0.0, 2.0 * np.pi)
            depth = rng.uniform(0.16, 0.32)
            tri = rng.uniform(0.05, 0.16)
            add_ding(cx, cy, rx, ry, angle, depth, tri, y_min, y_max)

    return depression, lip, rough_boost, cavity_ao


def height_to_normal_scharr(height, strength=10.0):
    """Isotropic 3x3 Scharr gradient normal map (OpenGL/Qt +Y tangent convention)."""
    h_u = np.roll(height, 1, axis=0)
    h_d = np.roll(height, -1, axis=0)
    h_l = np.roll(height, 1, axis=1)
    h_r = np.roll(height, -1, axis=1)
    h_ul = np.roll(h_u, 1, axis=1)
    h_ur = np.roll(h_u, -1, axis=1)
    h_dl = np.roll(h_d, 1, axis=1)
    h_dr = np.roll(h_d, -1, axis=1)

    gx = ((3.0 * h_ur + 10.0 * h_r + 3.0 * h_dr) - (3.0 * h_ul + 10.0 * h_l + 3.0 * h_dl)) / 32.0 * strength
    gy = ((3.0 * h_dl + 10.0 * h_d + 3.0 * h_dr) - (3.0 * h_ul + 10.0 * h_u + 3.0 * h_ur)) / 32.0 * strength
    nx = -gx
    ny = gy
    nz = np.ones_like(height)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([nx * inv_len * 0.5 + 0.5, ny * inv_len * 0.5 + 0.5, nz * inv_len * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def generate_weathered_table(size=2048):
    """Four-plank 2K ancient Mesopotamian cedar/tamarisk atlas with crisp grain, pores and carved wear."""
    rng = np.random.default_rng(2600)
    y, x = np.mgrid[:size, :size].astype(np.float32) / size

    n_planks = 4
    band_h = size // n_planks
    plank_f = y * n_planks
    plank_idx = np.clip(np.floor(plank_f).astype(np.int32), 0, n_planks - 1)
    plank_v = plank_f - plank_idx

    # Distinct per-plank tone, hue warmth, ring spacing and cathedral phase (matching the 4 modelled planks).
    plank_tones = np.array([0.95, 1.04, 0.92, 1.01], dtype=np.float32)[plank_idx]
    plank_warm = np.array([0.02, -0.015, 0.01, -0.02], dtype=np.float32)[plank_idx]
    plank_phase = np.array([0.11, 0.47, 0.83, 0.29], dtype=np.float32)[plank_idx]
    plank_freq = np.array([15.5, 18.0, 14.0, 17.0], dtype=np.float32)[plank_idx]

    # Broad grain warp + hand-planed surface undulation.
    warp = fbm(rng, size, (4, 8, 16, 32))
    adze_undulation = periodic_field(rng, size, 12, 16)
    broad_wear = fbm(rng, size, (3, 6, 12))

    # Subtle small wood knots that organically deflect nearby rings.
    knot_deflect = np.zeros((size, size), dtype=np.float32)
    knot_dark = np.zeros((size, size), dtype=np.float32)
    knot_bump = np.zeros((size, size), dtype=np.float32)
    for p in range(n_planks):
        kx = rng.uniform(0.12, 0.88)
        ky = (p + rng.uniform(0.24, 0.76)) / n_planks
        dx = ((x - kx + 0.5) % 1.0) - 0.5
        dy = (y - ky) * n_planks
        r2 = (dx / 0.048) ** 2 + (dy / 0.14) ** 2
        knot_deflect += 0.36 * np.exp(-r2 * 1.1) * np.sign(dy + 1e-4)
        knot_core = np.exp(-r2 * 5.2)
        knot_dark = np.maximum(knot_dark, knot_core * 0.42)
        knot_bump += knot_core * 0.06 - np.exp(-((np.sqrt(r2) - 0.55) / 0.14) ** 2) * 0.05

    # Asymmetric growth rings: narrow dense dark latewood bands + wider lighter earlywood.
    cathedral = 0.22 * np.sin(2.0 * np.pi * (x * 2.0 + plank_phase * 3.0))
    ring_phase = 2.0 * np.pi * (plank_v * plank_freq + plank_phase * 5.0 + 0.48 * warp + cathedral + knot_deflect)
    ring_wave = 0.5 + 0.5 * np.sin(ring_phase)
    latewood = ring_wave ** 2.6
    earlywood = 1.0 - latewood

    # Crisp high-frequency longitudinal wood fibers and open vessels/pores.
    fiber_med = periodic_field(rng, size, 28, 384)
    fiber_fine = periodic_field(rng, size, 64, 1024)
    micro_grain = periodic_field(rng, size, 256, 1024)
    pore_field = periodic_field(rng, size, 160, 1024)
    pores = np.clip((pore_field - 0.62) / 0.38, 0.0, 1.0) ** 1.4 * (0.35 + 0.65 * earlywood)

    # Physical carved wear: sharp scratches, seasoning checks and tetrahedral dice dings.
    depression, lip, wear_rough, wear_ao = _carve_table_features(rng, size, n_planks, band_h)

    # Natural unstained weathered cedar / tamarisk palette (harmonised with existing presets).
    base_rgb = np.array([0.67, 0.54, 0.39], dtype=np.float32)
    late_rgb = np.array([0.46, 0.34, 0.22], dtype=np.float32)
    bleach_rgb = np.array([0.80, 0.69, 0.53], dtype=np.float32)
    crevice_rgb = np.array([0.24, 0.17, 0.11], dtype=np.float32)

    # Blend earlywood and denser latewood + crisp longitudinal fiber texture.
    fiber_mod = np.clip(1.0 + 0.11 * fiber_med + 0.08 * fiber_fine + 0.04 * micro_grain + 0.07 * broad_wear, 0.72, 1.24)
    wood = base_rgb * (1.0 - 0.48 * latewood[:, :, None]) + late_rgb * (0.48 * latewood[:, :, None])
    wood = wood * plank_tones[:, :, None] * fiber_mod[:, :, None]
    wood[:, :, 0] += plank_warm
    wood[:, :, 2] -= plank_warm * 0.6

    # Sun-bleached & hand-rubbed pale wear patches across the tabletop.
    scuffs = np.clip(broad_wear * 0.85, 0.0, 1.0)
    albedo = wood * (1.0 - 0.26 * scuffs[:, :, None]) + bleach_rgb * (0.26 * scuffs[:, :, None])
    # Subtle knot core darkening and open wood pores.
    albedo = albedo * (1.0 - knot_dark[:, :, None]) + crevice_rgb * (knot_dark[:, :, None] * 0.85)
    albedo = albedo * (1.0 - 0.34 * pores[:, :, None]) + crevice_rgb * (0.34 * pores[:, :, None])
    # Only subtle crevice shadowing inside physical depressions (no thick painted brown lines),
    # plus a faint pale bruised shoulder highlight along fresh rims.
    albedo = albedo * (1.0 - wear_ao[:, :, None]) + crevice_rgb * (wear_ao[:, :, None] * 0.85)
    albedo = albedo + bleach_rgb * (lip[:, :, None] * 0.22)
    save_rgb(np.clip(albedo * 255.0, 0, 255).astype(np.uint8), "Table_albedo.png")

    # Continuous physical heightfield: smooth hand-planed cedar with subtle latewood relief
    # and crisp, deeper carved scratches, checks and dice dings.
    height = (
        0.62
        + 0.024 * adze_undulation
        + 0.036 * latewood
        + 0.017 * fiber_med
        + 0.013 * fiber_fine
        + 0.008 * micro_grain
        + knot_bump
        - 0.035 * pores
        - depression
        + lip
    )
    height = np.clip(height, 0.0, 1.0)
    save_gray(height, "Table_height.png")
    save_rgb(height_to_normal_scharr(height, strength=10.5), "Table_normal.png")

    # Roughness: hand-burnished latewood & raised shoulders (0.36-0.48) vs matte open pores & carved troughs (0.85-0.94).
    rough = (
        0.60
        - 0.12 * scuffs
        - 0.09 * latewood
        - 0.04 * fiber_fine
        - 0.16 * lip
        + 0.20 * pores
        + wear_rough
    )
    save_gray(np.clip(rough, 0.34, 0.94), "Table_roughness.png")


def generate_mudbrick(size=512):
    """Sun-baked Sumerian mudbrick wall plaster with straw inclusions and eroded brick courses."""
    rng = np.random.default_rng(2400)
    y, x = np.mgrid[:size, :size].astype(np.float32) / size

    # Subtle weathered plaster over horizontal mudbrick courses.
    rows = 8
    row_f = y * rows
    row_idx = np.floor(row_f).astype(np.int32)
    row_frac = row_f - row_idx
    col_f = x * 4 + (row_idx % 2) * 0.5
    col_frac = col_f - np.floor(col_f)

    mortar_h = np.exp(-np.minimum(row_frac, 1.0 - row_frac) ** 2 / 0.0025)
    mortar_v = np.exp(-np.minimum(col_frac, 1.0 - col_frac) ** 2 / 0.0012)
    courses = np.maximum(mortar_h, mortar_v * 0.65)

    plaster = fbm(rng, size, (4, 8, 16, 32, 64))
    grit = periodic_field(rng, size, 128, 128)
    # Tiny golden chopped-straw flecks characteristic of Mesopotamian mudbrick!
    straw = add_micro_scratches(rng, size, 420, (4, 14), intensity=0.22)

    ochre = np.array([0.74, 0.58, 0.41], dtype=np.float32)
    shadow_clay = np.array([0.52, 0.38, 0.26], dtype=np.float32)
    straw_col = np.array([0.86, 0.74, 0.50], dtype=np.float32)

    albedo = ochre * np.clip(1.0 + 0.16 * plaster[:, :, None] + 0.07 * grit[:, :, None], 0.72, 1.22)
    albedo = albedo * (1.0 - 0.22 * courses[:, :, None]) + shadow_clay * (0.22 * courses[:, :, None])
    straw_m = np.clip(-straw * 3.0, 0.0, 0.75)
    albedo = albedo * (1.0 - straw_m[:, :, None]) + straw_col * straw_m[:, :, None]
    save_rgb(np.clip(albedo * 255.0, 0, 255).astype(np.uint8), "Mudbrick_albedo.png")

    height = 0.55 + 0.22 * plaster + 0.10 * grit - 0.22 * courses + straw * 0.35
    save_rgb(height_to_normal(np.clip(height, 0.0, 1.0), strength=6.0), "Mudbrick_normal.png")


def generate_reed_screen(size=512):
    """Woven Mesopotamian marsh-reed screen with horizontal binding cords."""
    rng = np.random.default_rng(2500)
    y, x = np.mgrid[:size, :size].astype(np.float32) / size

    reeds = 44
    reed_phase = x * reeds
    reed_idx = np.floor(reed_phase).astype(np.int32)
    reed_u = reed_phase - reed_idx
    # Rounded cylindrical reed profile across each stalk.
    stalk = np.sqrt(np.clip(1.0 - (reed_u * 2.0 - 1.0) ** 2, 0.0, 1.0))

    tone_table = rng.uniform(0.84, 1.14, size=reeds).astype(np.float32)
    tones = tone_table[reed_idx % reeds]
    grain = periodic_field(rng, size, 64, 16)

    # Horizontal woven cord bands binding the reeds together.
    cord_y = (y * 6.0) % 1.0
    cord = np.exp(-((cord_y - 0.5) / 0.045) ** 2)

    straw_base = np.array([0.66, 0.55, 0.34], dtype=np.float32)
    cord_col = np.array([0.42, 0.31, 0.19], dtype=np.float32)
    albedo = straw_base * tones[:, :, None] * (0.62 + 0.44 * stalk[:, :, None] + 0.06 * grain[:, :, None])
    albedo = albedo * (1.0 - cord[:, :, None] * 0.85) + cord_col * (cord[:, :, None] * 0.85)
    save_rgb(np.clip(albedo * 255.0, 0, 255).astype(np.uint8), "Reed_albedo.png")

    height = stalk * 0.72 + cord * 0.25 + 0.03 * grain
    save_rgb(height_to_normal(np.clip(height, 0.0, 1.0), strength=7.0), "Reed_normal.png")


def generate_skies(w=512, h=256):
    """Equirectangular-friendly smooth sky gradients for Courtyard at Ur and Workshop at Dusk."""
    y = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    x = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]

    def build_sky(stops, sun_pos, sun_col, sun_radius, filename):
        sky = np.zeros((h, w, 3), dtype=np.float32)
        for i in range(len(stops) - 1):
            y0, c0 = stops[i]
            y1, c1 = stops[i + 1]
            mask = (y >= y0) & (y <= y1)
            t = np.clip((y - y0) / max(1e-5, y1 - y0), 0.0, 1.0)
            t = t * t * (3.0 - 2.0 * t)
            c = np.array(c0, dtype=np.float32) * (1.0 - t[:, :, None]) + np.array(c1, dtype=np.float32) * t[:, :, None]
            sky = np.where(mask[:, :, None], c, sky)

        # Warm solar glow on the Mesopotamian horizon.
        dx = np.minimum(np.abs(x - sun_pos[0]), 1.0 - np.abs(x - sun_pos[0])) * 2.0
        dy = (y - sun_pos[1])
        dist = np.sqrt(dx * dx + dy * dy)
        glow = np.exp(-dist / sun_radius) * 0.55 + np.exp(-dist / (sun_radius * 0.22)) * 0.65
        sky = np.clip(sky + np.array(sun_col, dtype=np.float32) * glow[:, :, None], 0.0, 1.0)
        save_rgb((sky * 255.0).astype(np.uint8), filename)

    # Courtyard at Ur: radiant azure zenith melting into sunlit Euphrates desert dust haze.
    build_sky(
        stops=[
            (0.00, [0.24, 0.44, 0.72]),
            (0.28, [0.46, 0.66, 0.85]),
            (0.46, [0.87, 0.79, 0.65]),
            (0.54, [0.82, 0.67, 0.48]),
            (0.70, [0.54, 0.40, 0.27]),
            (1.00, [0.26, 0.19, 0.13]),
        ],
        sun_pos=(0.35, 0.37),
        sun_col=[1.0, 0.86, 0.62],
        sun_radius=0.16,
        filename="Sky_courtyard.png",
    )

    # Workshop at Dusk: deep twilight indigo fading into burnished saffron-copper horizon.
    build_sky(
        stops=[
            (0.00, [0.09, 0.11, 0.22]),
            (0.26, [0.24, 0.18, 0.30]),
            (0.44, [0.72, 0.39, 0.24]),
            (0.52, [0.86, 0.56, 0.30]),
            (0.68, [0.34, 0.21, 0.14]),
            (1.00, [0.14, 0.09, 0.07]),
        ],
        sun_pos=(0.38, 0.45),
        sun_col=[1.0, 0.64, 0.32],
        sun_radius=0.14,
        filename="Sky_dusk.png",
    )


def generate_die_glow(size=256):
    """Feathered RGBA golden-ivory radial aura + delicate sunlit rosette ring for scoring dice."""
    y, x = np.mgrid[:size, :size].astype(np.float32) / (size - 1)
    dx = x * 2.0 - 1.0
    dy = y * 2.0 - 1.0
    r = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)

    # Soft central warm pool + gossamer delicate carved-sunburst outer ring (8 subtle lobes like Ur rosette!).
    pool = np.exp(-(r / 0.48) ** 2) * 0.48
    ring_r = 0.64 + 0.025 * np.cos(8.0 * ang)
    ring = np.exp(-((r - ring_r) / 0.075) ** 2) * 0.82
    outer_mist = np.exp(-((r - 0.68) / 0.22) ** 2) * 0.30
    edge_fade = np.clip(1.0 - np.clip((r - 0.72) / 0.26, 0.0, 1.0) ** 2, 0.0, 1.0)

    alpha = np.clip((pool + ring + outer_mist) * edge_fade, 0.0, 1.0)
    # Warm sunlit ivory-gold gradient (brighter pale gold on the ring & center).
    core = np.clip(ring * 0.9 + pool * 0.7, 0.0, 1.0)
    r_ch = 0.96 + 0.04 * core
    g_ch = 0.76 + 0.19 * core
    b_ch = 0.34 + 0.38 * core

    rgba = np.stack([r_ch, g_ch, b_ch, alpha], axis=-1)
    Image.fromarray(np.clip(rgba * 255.0, 0, 255).astype(np.uint8), mode="RGBA").save(
        OUT / "DieGlow.png", optimize=True
    )


if __name__ == "__main__":
    # Board, counter & die inlays (bump/normal + roughness + worn patina variants).
    process_inlay_material("Rivershell", seed=101, normal_strength=4.2, rough_base=0.31, rough_span=0.22,
                           scratches=90, patina_warmth=0.24, patina_darken=0.45)
    process_inlay_material("Lapis", seed=102, normal_strength=5.2, rough_base=0.26, rough_span=0.24,
                           scratches=40, patina_warmth=0.08, patina_darken=0.38)
    process_inlay_material("Redlimestone", seed=103, normal_strength=5.8, rough_base=0.44, rough_span=0.24,
                           scratches=55, patina_warmth=0.14, patina_darken=0.42)
    process_inlay_material("Oiledtimber", seed=104, normal_strength=6.5, rough_base=0.46, rough_span=0.26,
                           scratches=70, patina_warmth=0.12, patina_darken=0.48)
    process_inlay_material("Darkstone", seed=105, normal_strength=5.0, rough_base=0.38, rough_span=0.22,
                           scratches=35)
    process_inlay_material("Paletips", seed=106, normal_strength=3.6, rough_base=0.28, rough_span=0.18,
                           scratches=25)

    # Weathered ancient table & Mesopotamian architecture textures.
    generate_weathered_table()
    generate_furnishing_maps()
    generate_mudbrick()
    generate_reed_screen()
    generate_skies()
    generate_die_glow()
    print(f"Generated {len(list(OUT.glob('*.png')))} surface maps in {OUT}")

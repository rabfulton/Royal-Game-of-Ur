"""Author linear Radiance light probes for Quick 3D from the dome artwork."""

from pathlib import Path
import re

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
TEXTURES = ROOT / "assets/textures"
OUT = ROOT / "assets/probes"
WIDTH, HEIGHT = 512, 256

# Dome contribution, peak radiance and angular radius (degrees) of the source.
# Sunlight has a tight core. Diffusers in the gallery are much broader.
SOURCES = {
    "courtyard": (0.86, 95, 1.65),
    "river_terrace": (0.86, 82, 1.85),
    "dusk": (1.05, 62, 2.1),
    "lamplit": (1.10, 12, 4.0),
    "museum": (1.0, 4, 9.0),
}


def write_hdr(path, rgb):
    # Radiance flat RGBE scanlines. Each pixel shares a base-two exponent.
    rgb[rgb.max(axis=2) < 1e-8] = 0
    _, exponent = np.frexp(rgb.max(axis=2))
    rgbe = np.empty((HEIGHT, WIDTH, 4), dtype=np.uint8)
    rgbe[:, :, :3] = np.ldexp(rgb, 8 - exponent[:, :, None])
    rgbe[:, :, 3] = np.where(rgb.max(axis=2) > 0, exponent + 128, 0)
    header = f"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {HEIGHT} +X {WIDTH}\n"
    path.write_bytes(header.encode("ascii") + rgbe.tobytes())


def probe(name, pitch, yaw, color):
    # Quick 3D samples longitude with atan2(z, x). Our dome centres on -Z.
    az = ((np.arange(WIDTH) + 0.5) / WIDTH - 0.5) * 2 * np.pi
    el = (0.5 - (np.arange(HEIGHT)[:, None] + 0.5) / HEIGHT) * np.pi
    gain, peak, radius = SOURCES[name]
    if name == "museum":
        # Neutral ceiling bounce and an opposing strip of cool gallery light.
        wall = 0.026 + 0.08 * np.maximum(0, np.sin(el))
        strip = (np.cos(az - 0.8) > 0.82) & (np.abs(el - 0.55) < 0.105)
        base = wall[:, :, None] + strip[:, :, None] * [0.78, 0.88, 1.0]
    else:
        with Image.open(TEXTURES / f"Backdrop_{name}.jpg") as image:
            pixels = np.asarray(image.convert("RGB").resize((WIDTH, HEIGHT)), dtype=float)
        srgb = np.roll(pixels, -WIDTH // 4, axis=1) / 255
        base = np.where(srgb <= 0.04045, srgb / 12.92, ((srgb + 0.055) / 1.055) ** 2.4)

    # The direction back to the key is its rotated local +Z axis.
    elevation = np.radians(-pitch)
    longitude = np.pi / 2 - np.radians(yaw)
    dot = (np.sin(el) * np.sin(elevation)
           + np.cos(el) * np.cos(elevation) * np.cos(az - longitude))
    d = (dot - 1) / np.radians(radius) ** 2
    source = peak * (np.exp(d) + 0.018 * np.exp(d / 12))
    tint = (np.frombuffer(bytes.fromhex(color), dtype=np.uint8) / 255) ** 2.2
    return base * gain + source[:, :, None] * tint


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    presets = (ROOT / "qml/EnvironmentPresets.js").read_text(encoding="utf-8")
    keys = re.findall(r'panorama: "(\w*)",[^\n]*\s+keyRotation: Qt.vector3d\(([-\d.]+), '
                      r'([-\d.]+), 0\), keyColor: "#([\da-fA-F]{6})"', presets)
    if {key[0] or "museum" for key in keys} != SOURCES.keys():
        raise ValueError("Expected a key direction and colour for each environment")
    for panorama, pitch, yaw, color in keys:
        name = panorama or "museum"
        write_hdr(OUT / f"{name}.hdr", probe(name, float(pitch), float(yaw), color))

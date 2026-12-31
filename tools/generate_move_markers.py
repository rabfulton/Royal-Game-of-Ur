"""Author feathered plaque decals. Distances are in mm on a 34 mm tile."""

from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parents[1] / "assets/textures"
axis = (np.arange(512) + 0.5) * 34 / 512 - 17
x, y = np.meshgrid(axis, axis)
r = np.hypot(x, y)
angle = np.arctan2(y, x)


def save(name, rgb, alpha):
    rgba = np.dstack((rgb, alpha * 255)).clip(0, 255).astype(np.uint8)
    size = 64 if name == "Dot" else 256
    Image.fromarray(rgba).resize((size, size), Image.Resampling.LANCZOS).save(OUT / f"Move{name}.png")


def engraved(name, distance, color, outline=0.55):
    # A pale bevel on the upper left, dark keyline and diffuse spill on the plaque.
    dy, dx = np.gradient(distance, axis[1] - axis[0])
    bevel = np.clip((-dx - dy) * 0.66, -0.6, 1) * np.clip(1 + distance / 0.65, 0, 1)
    face = np.array(color) + bevel[:, :, None] * [94, 110, 110]
    rim = np.where((distance < outline)[:, :, None], [42, 23, 15], color)
    rgb = np.where((distance <= 0)[:, :, None], face, rim)
    alpha = np.where(distance < outline, 1, 0.42 * np.exp(-((distance - outline) / 1.65) ** 2))
    save(name, rgb, alpha)


if __name__ == "__main__":
    gold = [255, 184, 54]
    engraved("Ring", abs(r - 12.2) - 0.95, gold)
    # Break the ring into four brackets outside the opposing counter's rim.
    notch = 2.25 - np.minimum(abs(x), abs(y))
    engraved("Capture", np.maximum(abs(r - 13.4) - 1.32, notch), [255, 74, 40])
    engraved("Rosette", abs(r - 11.5 - 1.65 * np.cos(8 * angle)) - 1.03, [69, 206, 255])
    shaft = np.maximum(abs(x) - 2.45, abs(y + 4.5) - 7.5)
    head = np.maximum((abs(x) + y - 13) / np.sqrt(2), 2 - y)
    engraved("Exit", np.minimum(shaft, head), gold)
    engraved("Dot", r - 7.5, gold, outline=2.25)
    # White falloff is tinted per counter in the scene.
    pool = np.exp(-((r - 11.35) / 2.1) ** 2)
    save("Pool", np.full((*r.shape, 3), 255), 0.68 * pool + 0.32 * (abs(r - 11.45) < 0.65))

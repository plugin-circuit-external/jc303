# /// script
# dependencies = ["numpy", "pillow"]
# ///
"""Draws the editor's silver knob, switch, sequencer buttons and step selector: uv run wclap/artwork.py

The original's pictures of these five don't say where they come from. These are computed from scratch, in the same sizes and frames.
"""
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).parent.parent / "src/gui/midilabv2/resources"
SUPER = 6  # drawn this much larger, then averaged


def grid(width, height):
    y, x = np.mgrid[0 : height * SUPER, 0 : width * SUPER]
    return (x + 0.5) / SUPER, (y + 0.5) / SUPER


def inside(distance, soft=1 / SUPER):
    return np.clip(0.5 - distance / soft, 0, 1)


class Canvas:
    def __init__(self, width, height):
        self.colour, self.alpha = np.zeros((height * SUPER, width * SUPER, 3)), np.zeros((height * SUPER, width * SUPER))

    def paint(self, mask, colour):
        colour = np.asarray(colour, dtype=float)
        mask = np.broadcast_to(mask, self.alpha.shape)
        self.colour = self.colour * (1 - mask[..., None]) + colour * mask[..., None]  # premultiplied
        self.alpha = self.alpha * (1 - mask) + mask

    def pixels(self):
        h, w = self.alpha.shape
        small = lambda a: a.reshape(h // SUPER, SUPER, w // SUPER, SUPER, -1).mean(axis=(1, 3))
        alpha, colour = small(self.alpha), small(self.colour)
        return np.concatenate([np.clip(colour / np.maximum(alpha, 1e-6), 0, 255), alpha * 255], axis=2).round().astype(np.uint8)


def grey(value):
    return np.repeat(np.asarray(value, dtype=float)[..., None], 3, axis=-1)


def knob(frame, frames, size=64):
    x, y = grid(size, size)
    x, y = x - size / 2, y - size / 2
    radius, light = np.hypot(x, y), -(x + y) / size  # light from the top left
    turn = np.radians(-140 + 280 * frame / (frames - 1))
    angle = np.arctan2(x, -y) - turn
    c = Canvas(size, size)
    c.paint(inside(radius - 31.5), grey(34 + 26 * light))  # skirt
    c.paint(inside(np.abs(radius - 30.8) - 0.4) * 0.5, grey(70 + 50 * light))
    grip = 25.6 + 1.5 * np.cos(9 * angle)  # nine rounded grips, one of them under the mark
    c.paint(inside(radius - grip - 1.2, 2.5) * 0.6, [8, 8, 8])
    c.paint(inside(radius - grip), grey(66 + 26 * light))
    c.paint(inside(np.abs(radius - grip + 0.8) - 0.45) * 0.55, grey(np.clip(98 + 110 * light, 20, 220)))
    c.paint(inside(radius - 18.6), [22, 22, 24])
    shine = np.arctan2(y, x)
    metal = 168 + 42 * np.cos(2 * (shine - np.radians(228))) + 16 * np.cos(6 * shine + 0.7) + 5 * np.sin(radius * 5)
    c.paint(inside(radius - 17.8), np.stack([metal * 0.985, metal, metal * 1.02], axis=-1))
    c.paint(inside(np.abs(radius - 17.2) - 0.45) * 0.7, grey(170 + 150 * light))
    along, across = x * np.sin(turn) - y * np.cos(turn), x * np.cos(turn) + y * np.sin(turn)
    line = np.hypot(across, along - np.clip(along, 20.6, 24.4)) - 1.25
    c.paint(inside(line), [246, 246, 242])
    return c.pixels()


def key(width, height, face, lit, border=2.5, corner=5.0):
    """A push button: a dark frame, the key in it, and a lamp below the key's face when lit."""
    x, y = grid(width, height)
    x, y = x - width / 2, y - height / 2

    def box(inset, round_by):
        qx, qy = np.abs(x) - (width / 2 - inset - round_by), np.abs(y) - (height / 2 - inset - round_by)
        return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - round_by

    c, face = Canvas(width, height), np.asarray(face, dtype=float)
    c.paint(inside(box(0.5, corner)), [12, 12, 13])
    shape = box(border, corner - 1.5)
    c.paint(inside(shape), face[None, None] * (1.08 - 0.22 * (y / height + 0.5))[..., None])
    if lit is not None:
        glow = np.exp(-((x / (width * 0.36)) ** 2 + (y / (height * 0.36)) ** 2))[..., None]
        c.paint(inside(shape), np.clip(np.asarray(lit) * (0.72 + 0.28 * glow) + np.array([255, 255, 255]) * 0.55 * glow**2, 0, 255))
    c.paint(inside(np.abs(shape + 0.9) - 0.4) * np.clip(-1.1 * y / height, 0, 1), [255, 255, 255])
    c.paint(inside(np.abs(shape + 0.9) - 0.4) * np.clip(1.1 * y / height, 0, 1), [0, 0, 0])
    return c.pixels()


def save(name, frames):
    Image.fromarray(np.concatenate(frames)).save(OUT / name, optimize=True)


save("knob_large_silver.png", [knob(i, 128) for i in range(128)])
save("switch.png", [key(62, 65, [44, 41, 41], None, 5), key(62, 65, [44, 41, 41], [62, 200, 50], 5)])
save("sequencer-button1.png", [key(78, 48, [140, 139, 133], None), key(78, 48, [140, 139, 133], [226, 20, 28])])
save("sequencer-button2.png", [key(78, 48, [56, 56, 57], None), key(78, 48, [56, 56, 57], [226, 20, 28])])
save("sequencer_step_selector.png", [key(62, 34, [52, 52, 53], lamp, 4) for lamp in (None, [120, 150, 240], [232, 60, 40])])
